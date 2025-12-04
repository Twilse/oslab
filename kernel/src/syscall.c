#include "klib.h"
#include "cte.h"
#include "sysnum.h"
#include "vme.h"
#include "serial.h"
#include "loader.h"
#include "proc.h"
#include "timer.h"
#include "file.h"

typedef int (*syshandle_t)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);

extern void *syscall_handle[NR_SYS];

void do_syscall(Context *ctx) {
  // TODO: WEEK2-interrupt call specific syscall handle and set ctx register
  int sysnum = (int)ctx->eax;
  uint32_t arg1 = ctx->ebx;
  uint32_t arg2 = ctx->ecx;
  uint32_t arg3 = ctx->edx;
  uint32_t arg4 = ctx->esi;
  uint32_t arg5 = ctx->edi;
  int res;
  if (sysnum < 0 || sysnum >= NR_SYS) {
    res = -1;
  } else {
    res = ((syshandle_t)(syscall_handle[sysnum]))(arg1, arg2, arg3, arg4, arg5);
  }
  ctx->eax = res;
}

int sys_write(int fd, const void *buf, size_t count) {
  // TODO: rewrite me at Lab3-1
  proc_t *curr_thread = proc_curr();
  file_t *file = proc_getfile(curr_thread, fd);
  if(file == NULL) return -1;
  return fwrite(file, buf, count);
//  return serial_write(buf, count);
}

int sys_read(int fd, void *buf, size_t count) {
  // TODO: rewrite me at Lab3-1
    proc_t *curr_thread = proc_curr();
    file_t *file = proc_getfile(curr_thread, fd);
    if(file == NULL) return -1;
    return fread(file, buf, count);
//  return serial_read(buf, count);
}

int sys_brk(void *addr) {
  // TODO: WEEK3-virtual-memory
   proc_t * proc = proc_curr();// uncomment me in WEEK3-virtual-memory
//  size_t brk = proc->brk; // rewrite me
  size_t brk = proc->group_leader->brk;//week7
  size_t new_brk = PAGE_UP(addr); // rewrite me
  if (brk == 0) {
    proc_curr()->brk = new_brk; // uncomment me in WEEK3-virtual-memory
  } else if (new_brk > brk) {
//    TODO();
    PD *curr_pd = vm_curr();
    vm_map(curr_pd, brk, new_brk - brk, 7);
    proc->brk = new_brk;
  } else if (new_brk < brk) {
    // can just do nothing
    // recover memory, Lab 1 extend
    PD *curr_pd = vm_curr();
    vm_unmap(curr_pd, new_brk, brk - new_brk);
    proc->brk = new_brk;
  }
  return 0;
}

void sys_sleep(int ticks) {
  // TODO(); // WEEK2-interrupt
  uint32_t beg_tick = get_tick();
  while(get_tick() - beg_tick <= ticks){
//    sti(); hlt(); cli(); // chage to me in WEEK2-interrupt
      proc_yield(); // change to me in WEEK4-process-api
    // thread_yield();
  }
//  return;
}

int sys_exec(const char *path, char *const argv[]) {
  // TODO(); // WEEK2-interrupt, WEEK3-virtual-memory
  // DEFAULT
//  proc_t *proc = proc_curr();
//  PD *pd = NULL;
////  proc_t *proc = proc_alloc();
//  assert(proc);
//  if(load_user(pd, proc->ctx, path, argv) != 0){
////      proc_free(proc);
//      return -1;
//  }
//  irq_iret(proc->ctx);

  proc_t *proc = proc_curr();
  if (!proc) return -1;

  if(proc->tgid != proc->pid){
      kstack_t *curr_kstack = proc->kstack;
      proc->kstack = proc->group_leader->kstack;
      proc->group_leader->kstack = curr_kstack;
      proc = proc->group_leader;
  }

  /* 1) 分配新的页目录 */
  PD *pd_new = vm_alloc();
  if (!pd_new) {
      return -1;
  }

  /* 2) 尝试把用户程序加载到 pd_new 管理的虚拟地址空间 */
  /* load_user 的签名在你的代码里可能是 (PD*, ctx, name, argv) */
  if (load_user(pd_new, proc->ctx, path, argv) != 0) {
    /* 加载失败：回收新分配的页目录（如果实现了 vm_teardown） */
    vm_teardown(pd_new);//todo
    return -1;
  }

  /* 3) 加载成功：切换进程的页目录与 CR3 */
  PD *old_pd = proc->pgdir;
  proc->pgdir = pd_new;


  /* 切换 CR3 使新页表生效（会刷新 TLB） */
  set_cr3(pd_new);

///* before teardown */
  /* 4) 更新当前进程内核栈在 TSS 中的值（每进程独立内核栈） */
  set_tss(KSEL(SEG_KDATA), (uint32_t)proc->kstack + PGSIZE);
  if (old_pd && old_pd != pd_new) {
//    vm_teardown(old_pd);//todo week10:这里的vm_teardown有问题，删了能过除了rmtest的所有
//      Log("sys_exec: vm_teardown(old_pd) done");

  }

  //销毁除了主线程以外的线程，并重置thread_group与thread_num的值
  proc_t *thread = proc->thread_group;
  while(thread != NULL){
    proc_t *next = thread->thread_group;
    thread_free(thread);
    thread = next;
    }

  proc->thread_group = NULL;
  proc->thread_num = 1;

  proc_run(proc);

//    Log("exec success");
  irq_iret(proc->ctx);

  while(1);
}

int sys_getpid() {
//  TODO(); // WEEK3-virtual-memory
  proc_t *curr_proc = proc_curr();
  if (!curr_proc) return -1;
//  return (int)curr_proc->pid;
  return (int)curr_proc->tgid;
}

int sys_gettid() {
//  TODO(); // Lab2-1
  proc_t *curr_proc = proc_curr();
  if (!curr_proc) return -1;
  return (int)curr_proc->pid;
}

void sys_yield() {
  proc_yield();
}

int sys_fork() {
//  TODO(); // WEEK4-process-api
    proc_t *new_proc = proc_alloc();
    if(new_proc == NULL) return -1;
    proc_copycurr(new_proc);
    proc_addready(new_proc);
    return (int)new_proc->pid;
}

void sys_exit_group(int status);
void sys_exit(int status) {
//  TODO();
  proc_t *curr_proc = proc_curr();
  if(curr_proc->tgid != curr_proc->pid){//非主线程
      proc_t *leader = curr_proc->group_leader;
      if(curr_proc->detached == 1){
          proc_t *prev = leader;
          proc_t *thread = prev->thread_group;

          while(thread != NULL){
              if(thread == curr_proc){
                  prev->thread_group = thread->thread_group;
                  break;
              }
              prev = thread;
              thread = thread->thread_group;
          }

          proc_set_kernel_parent(curr_proc);
      }
      leader->thread_num--;
      proc_makezombie(curr_proc, status);
      INT(0x81);
  }else{
      while(curr_proc->thread_num > 1){ // cv-like operation
          proc_yield();
      }

      assert(curr_proc->thread_num <= 1);

      sys_exit_group(status);
  }
}

void sys_exit_group(int status) {
//  TODO();
  // WEEK4 process api
//  proc_t *curr_proc = proc_curr();
  proc_t *curr_proc = proc_curr()->group_leader;//week7

  proc_t *thread = curr_proc->thread_group;
  while(thread != NULL){
      proc_t *next = thread->thread_group;
      thread_free(thread);
      thread = next;
  }


  proc_makezombie(curr_proc, status);
  INT(0x81);
  assert(0);

}

int sys_wait(int *status) {
//  TODO(); // WEEK4 process api
  proc_t *curr_proc = proc_curr()->group_leader;//week7 之前直接在proc_curr()上操作，现在需要在proc_curr()->group_leader上操作。
  if(curr_proc->child_num == 0) return -1;
//  proc_t *zombie = proc_findzombie(curr_proc);
//  while(zombie == NULL){
//    proc_yield();
//    zombie = proc_findzombie(curr_proc);
//  }
  sem_p(&curr_proc->zombie_sem);
  proc_t *zombie = proc_findzombie(curr_proc);
  if(status != NULL){
    *status = zombie->exit_code;
  }
  int pid = (int)zombie->pid;
  proc_free(zombie);
  curr_proc->child_num--;
  return pid;

}

int sys_sem_open(int value) {
//  TODO(); // WEEK5-semaphore
//    proc_t *curr_proc = proc_curr();
    proc_t *curr_proc = proc_curr()->group_leader;
    int new_usem_idx = proc_allocusem(curr_proc);
    if(new_usem_idx < 0){
        return -1;
    }
    usem_t *empty_usem = usem_alloc(value);
    if(empty_usem == NULL){
        return -1;
    }
    curr_proc->usems[new_usem_idx] = empty_usem;
    return new_usem_idx;
}

int sys_sem_p(int sem_id) {
//  TODO(); // WEEK5-semaphore
//    proc_t *curr_proc = proc_curr();
    proc_t *curr_proc = proc_curr()->group_leader;
    usem_t *usem = proc_getusem(curr_proc, sem_id);
    if(usem == NULL) return -1;
    sem_p(&usem->sem);
    return 0;
}

int sys_sem_v(int sem_id) {
//  TODO(); // WEEK5-semaphore
//    proc_t *curr_proc = proc_curr();
    proc_t *curr_proc = proc_curr()->group_leader;
    usem_t *usem = proc_getusem(curr_proc, sem_id);
    if(usem == NULL) return -1;
    sem_v(&usem->sem);
    return 0;
}

int sys_sem_close(int sem_id) {
//  TODO(); // WEEK5-semaphore
//    proc_t *curr_proc = proc_curr();
    proc_t *curr_proc = proc_curr()->group_leader;
    usem_t *usem = proc_getusem(curr_proc, sem_id);
    if(usem == NULL) return -1;
    usem_close(usem);
    curr_proc->usems[sem_id] = NULL;

    return 0;
}

int sys_open(const char *path, int mode) {
//  TODO(); // Lab3-1
    proc_t *curr_proc = proc_curr();
    proc_t *curr_proc_leader = curr_proc->group_leader;
    int fd = proc_allocfile(curr_proc);
    if(fd < 0) return -1;
    file_t *file = fopen(path, mode, 0);
    if(file == NULL) return -1;
    curr_proc_leader->files[fd] = file;
    return fd;
}

int sys_close(int fd) {
//  TODO(); // Lab3-1
    proc_t *curr_thread = proc_curr();
    file_t *file = proc_getfile(curr_thread, fd);
    if(file == NULL) return -1;
    fclose(file);
    curr_thread->group_leader->files[fd] = NULL;
    return 0;
}

int sys_dup(int fd) {
//  TODO(); // Lab3-1
    proc_t *curr_thread = proc_curr();
    proc_t *curr_thread_leader = curr_thread->group_leader;
    int new_fd = proc_allocfile(curr_thread);
    file_t *file = proc_getfile(curr_thread, fd);
    if(new_fd < 0 || file == NULL) return -1;
    curr_thread_leader->files[new_fd] = fdup(file);
    return new_fd;
}

uint32_t sys_lseek(int fd, uint32_t off, int whence) {
//  TODO(); // Lab3-1
    proc_t *curr_thread = proc_curr();
    file_t *file = proc_getfile(curr_thread, fd);
    if(file == NULL) return -1;
    return fseek(file, off, whence);
}

int sys_fstat(int fd, struct stat *st) {
//  TODO(); // Lab3-1
    proc_t *curr_thread = proc_curr();
    file_t *file = proc_getfile(curr_thread, fd);
    if(file == NULL) return -1;
    switch (file->type) {
        case TYPE_FILE:{
            inode_t *inode = file->inode;
            st->type = itype(inode);
            st->size = isize(inode);
            st->node = ino(inode);
            return 0;
        }
        case TYPE_DEV:{
            st->type = TYPE_DEV;
            st->size = 0;
            st->node = 0;
            return 0;
        }
        case TYPE_PIPE:{
            st->type = TYPE_PIPE;
            st->size = file->pipe->full;
            st->node = 0;
            return 0;
        }
        case TYPE_FIFO:{
            st->type = TYPE_FIFO;
            st->size = file->pipe->full;
            st->node = ino(file->inode);
            return 0;
        }
        default:
            return -1;
    }
}

int sys_chdir(const char *path) {
//  TODO(); // Lab3-2
    proc_t *curr_proc_leader = proc_curr()->group_leader;
    inode_t *file = iopen(path, TYPE_NONE);
    if(file == NULL) return -1;
    if(itype(file) != TYPE_DIR){
        iclose(file);
        return -1;
    }
    if(curr_proc_leader->cwd != NULL) iclose(curr_proc_leader->cwd);
    curr_proc_leader->cwd = file;
    return 0;
}

int sys_unlink(const char *path) {
  return iremove(path);
}

// optional syscall

void *sys_mmap() {
//  TODO();
    PD *pg_curr = proc_curr()->pgdir;
    for(size_t va = USR_MEM; va < VIR_MEM; va += PGSIZE){
        if(vm_walk(pg_curr, va, 0) == NULL){//未映射
            vm_map(pg_curr, va, PGSIZE, 7);//todo:prot=7 or other?
            return (void *)va;
        }
    }
    return NULL;
}

void sys_munmap(void *addr) {
//  TODO();
    vm_unmap(proc_curr()->pgdir, PAGE_DOWN(addr), PGSIZE);
}

int sys_clone(int (*entry)(void*), void *stack, void *arg, void (*ret_entry)(void)){
//  TODO();
    proc_t *new_thread = proc_alloc();
    proc_t *curr_proc = proc_curr();
    proc_t *main_thread = curr_proc->group_leader;
    if(new_thread == NULL) return -1;
    new_thread->tgid = curr_proc->tgid;
    new_thread->group_leader = main_thread;

    proc_t *thread = main_thread;
    while (thread->thread_group != NULL) thread = thread->thread_group;//todo
    thread->thread_group = new_thread;
    new_thread->thread_group = NULL;

    new_thread->parent = NULL;
    main_thread->thread_num++;

    vm_teardown(new_thread->pgdir);
    new_thread->pgdir = main_thread->pgdir;

    char *stack_top = stack;
    stack_top -= 4 /*todo (sizeof arg)*/;
    *(size_t*)stack_top = (size_t)arg;
    stack_top -= (sizeof ret_entry);
    *(size_t*)stack_top = (size_t)ret_entry;

    Context *ctx = new_thread->ctx;
    ctx->eip = (uint32_t)entry;
    ctx->esp = (uint32_t)stack_top;

    ctx->cs = USEL(SEG_UCODE);
    ctx->ds = USEL(SEG_UDATA);
    ctx->ss = USEL(SEG_UDATA);
    ctx->eflags = 0x202;

    proc_addready(new_thread);
    return (int)new_thread->pid;

}

int sys_join(int tid, void **retval) {
//  TODO();
    proc_t *thread = pid2proc(tid);
    if(thread == NULL) return -1;
    proc_t *curr = proc_curr();

    if(curr == thread || thread->joinable != 1) return 3;//3: ESRCH 意思是传入的线程ID不存在，查无此线程。
    thread->joinable = 0;
    sem_p(&thread->join_sem);
    if(retval != NULL){
        *retval = (void *)thread->exit_code;
    }
    return 0;
}

int sys_detach(int tid) {
//  TODO();
    return thread_detach(tid);
}

//int sys_kill(int pid) {
////  TODO();
//    proc_t *proc = pid2proc(pid);
//    if(proc == NULL || proc->pid != proc->tgid){
//        return -1;
//    }
//    proc_t *thread = proc->thread_group;
//    while(thread != NULL){
//        proc_t *next = thread->thread_group;
//        thread_free(thread);
//        thread = next;
//    }
//    proc_makezombie(proc, 9);//与Linux对齐，被kill的进程返回值是9。
//    if(proc == proc_curr()){
//        INT(0x81);
//    }
//    return 0;
//}

int sys_kill(int pid, int signo) {
//  TODO();
    proc_t *proc = pid2proc(pid);
    if(proc == NULL){
        return 3;//和Linux中的ESRCH对齐
    }
    if(signo < 0 || signo >= SIGNAL_NUM){
        return 22;//与Linux中的EINVAL相同，意思是Invalid signal。
    }

    switch (signo) {
        case SIGSTOP:
        case SIGCONT:
        case SIGKILL:
            proc->sigaction[signo](signo, proc);
            break;
        default:
        {
            list_t *start = &proc->sigpending_queue;
            bool has_sig = false;
            for(list_t *curr_node = start->prev; curr_node != start && curr_node != NULL; curr_node = curr_node->prev){
                if((int)curr_node->ptr == signo) {
                    has_sig = true;
                    break;
                }
            }
            if(has_sig) break;
            list_enqueue(&proc->sigpending_queue, (void *)signo);
            break;
        }
    }
    return 0;
}

int sys_cv_open() {
//  TODO();
    return sys_sem_open(0);
}

int sys_cv_wait(int cv_id, int sem_id) {
//  TODO();
    proc_t *curr_proc = proc_curr();
    usem_t *usem_mutex = proc_getusem(curr_proc, sem_id);
    usem_t *usem_cv = proc_getusem(curr_proc, cv_id);
    if(usem_mutex == NULL || usem_cv == NULL) return -1;
    sys_sem_v(sem_id);
    sys_sem_p(cv_id);
    sys_sem_p(sem_id);
    return 0;
}

int sys_cv_sig(int cv_id) {
//  TODO();
    return sys_sem_v(cv_id);
}

int sys_cv_sigall(int cv_id) {
//  TODO();
    proc_t *curr_proc = proc_curr();
    usem_t *usem = proc_getusem(curr_proc, cv_id);
    if(usem == NULL) return -1;

    while(usem->sem.value < 0){
        sem_v(&usem->sem);
    }
    return 0;
}

int sys_cv_close(int cv_id) {
//  TODO();
    return sys_sem_close(cv_id);
}

int sys_pipe(int fd[2]) {
//  TODO();
    file_t *pipe_files[2];
    proc_t *curr_thread = proc_curr();

    if (pipe_open(pipe_files) < 0) {
        return -1;
    }

    // 分配文件描述符
    int read_fd = proc_allocfile(curr_thread);
    if(read_fd < 0) goto bad;
    fd[0] = read_fd;
    curr_thread->group_leader->files[read_fd] = pipe_files[0];

    int write_fd = proc_allocfile(curr_thread);
    if(write_fd < 0) goto bad;
    fd[1] = write_fd;
    curr_thread->group_leader->files[write_fd] = pipe_files[1];


    return 0;
    bad:
    fclose(pipe_files[0]);
    fclose(pipe_files[1]);
    return -1;
}

int sys_mkfifo(const char *path, int mode){
//  TODO();
    file_t *file = mkfifo(path, mode);
    if(file == NULL) return -1;
    proc_t *curr_thread = proc_curr();
    int fifo_fd = proc_allocfile(curr_thread);
    if(fifo_fd < 0){
        fclose(file);
        return -1;
    }
    curr_thread->group_leader->files[fifo_fd] = file;
    return fifo_fd;
}

int sys_link(const char *oldpath, const char *newpath) {
//  TODO();
    return flink(oldpath, newpath);
}

int sys_symlink(const char *oldpath, const char *newpath) {
//  TODO();
    return fsymlink(oldpath, newpath);
}

int sys_sigaction(int signo, const void *act, void **oldact){
    // WEEK8-signal: set new signal action handler
//    TODO();
    if(signo < 0 || signo >= SIGNAL_NUM){
        return 22;//与Linux中的EINVAL相同，意思是Invalid signal。
    }
    proc_t *proc = proc_curr();
    if(oldact != NULL){
        *oldact = proc->sigaction[signo];
    }
    proc->sigaction[signo] = act;
    return 0;
}

int sys_sigprocmask(int how, const int set, int *oldset){
    // WEEK8-signal: set new signal action handler
//    TODO();
    proc_t *proc = proc_curr();
    if(oldset != NULL){
        *oldset = proc->sigblocked;
    }
    switch (how) {
        case SIG_BLOCK:
            proc->sigblocked |= set;
            break;
        case SIG_UNBLOCK:
            proc->sigblocked &= (~set);
            break;
        case SIG_SETMASK:
            proc->sigblocked = set;
            break;
        default:
            break;
    }
    return 0;
}

void *syscall_handle[NR_SYS] = {
  [SYS_write] = sys_write,
  [SYS_read] = sys_read,
  [SYS_brk] = sys_brk,
  [SYS_sleep] = sys_sleep,
  [SYS_exec] = sys_exec,
  [SYS_getpid] = sys_getpid,
  [SYS_gettid] = sys_gettid,
  [SYS_yield] = sys_yield,
  [SYS_fork] = sys_fork,
  [SYS_exit] = sys_exit,
  [SYS_exit_group] = sys_exit_group,
  [SYS_wait] = sys_wait,
  [SYS_sem_open] = sys_sem_open,
  [SYS_sem_p] = sys_sem_p,
  [SYS_sem_v] = sys_sem_v,
  [SYS_sem_close] = sys_sem_close,
  [SYS_open] = sys_open,
  [SYS_close] = sys_close,
  [SYS_dup] = sys_dup,
  [SYS_lseek] = sys_lseek,
  [SYS_fstat] = sys_fstat,
  [SYS_chdir] = sys_chdir,
  [SYS_unlink] = sys_unlink,
  [SYS_mmap] = sys_mmap,
  [SYS_munmap] = sys_munmap,
  [SYS_clone] = sys_clone,
  [SYS_join] = sys_join,
  [SYS_detach] = sys_detach,
  [SYS_kill] = sys_kill,
  [SYS_cv_open] = sys_cv_open,
  [SYS_cv_wait] = sys_cv_wait,
  [SYS_cv_sig] = sys_cv_sig,
  [SYS_cv_sigall] = sys_cv_sigall,
  [SYS_cv_close] = sys_cv_close,
  [SYS_pipe] = sys_pipe,
  [SYS_mkfifo] = sys_mkfifo,
  [SYS_link] = sys_link,
  [SYS_symlink] = sys_symlink,
  [SYS_sigaction] = sys_sigaction,
  [SYS_sigprocmask] = sys_sigprocmask,
  // [SYS_spinlock_open] = sys_spinlock_open,
  // [SYS_spinlock_acquire] = sys_spinlock_acquire,
  // [SYS_spinlock_release] = sys_spinlock_release,
  // [SYS_spinlock_close] = sys_spinlock_close,
};
