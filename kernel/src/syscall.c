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
  return serial_write(buf, count);
}

int sys_read(int fd, void *buf, size_t count) {
  // TODO: rewrite me at Lab3-1
  return serial_read(buf, count);
}

int sys_brk(void *addr) {
  // TODO: WEEK3-virtual-memory
   proc_t * proc = proc_curr();// uncomment me in WEEK3-virtual-memory
  size_t brk = proc->brk; // rewrite me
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
  return;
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

//    Log("start sys_exec");

  proc_t *proc = proc_curr();
  if (!proc) return -1;

  /* 1) 分配新的页目录 */
  PD *pd_new = vm_alloc();
  if (!pd_new) {
      return -1;
  }

  /* 2) 尝试把用户程序加载到 pd_new 管理的虚拟地址空间 */
  /* load_user 的签名在你的代码里可能是 (PD*, ctx, name, argv) */
  if (load_user(pd_new, proc->ctx, path, argv) != 0) {
    /* 加载失败：回收新分配的页目录（如果实现了 vm_teardown） */
//    Log("load failed");
    vm_teardown(pd_new);//todo
    return -1;
  }

  /* 3) 加载成功：切换进程的页目录与 CR3 */
  PD *old_pd = proc->pgdir;
  proc->pgdir = pd_new;

  //debug
//    Log("sys_exec: pd_new=%p old_pd=%p", pd_new, old_pd);
//    Log("sys_exec: about to set_cr3(pd_new)");

  /* 切换 CR3 使新页表生效（会刷新 TLB） */
  set_cr3(pd_new);

//    Log("sys_exec: set_cr3 done, current CR3=%p", get_cr3());
///* before teardown */
//    Log("sys_exec: about to vm_teardown(old_pd=%p)", old_pd);
  /* 4) 更新当前进程内核栈在 TSS 中的值（每进程独立内核栈） */
  set_tss(KSEL(SEG_KDATA), (uint32_t)proc->kstack + PGSIZE);
  if (old_pd && old_pd != pd_new) {
    vm_teardown(old_pd);//todo
//      Log("sys_exec: vm_teardown(old_pd) done");

  }

//    Log("exec success");
  irq_iret(proc->ctx);

  while(1);
}

int sys_getpid() {
//  TODO(); // WEEK3-virtual-memory
  proc_t *curr_proc = proc_curr();
  if (!curr_proc) return -1;
  return (int)curr_proc->pid;
}

int sys_gettid() {
  TODO(); // Lab2-1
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

void sys_exit(int status) {
  TODO();
}

void sys_exit_group(int status) {
//  TODO();
  // WEEK4 process api
  proc_t *curr_proc = proc_curr();
  proc_makezombie(curr_proc, status);
  INT(0x81);
  assert(0);

}

int sys_wait(int *status) {
//  TODO(); // WEEK4 process api
  proc_t *curr_proc = proc_curr();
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
    proc_t *curr_proc = proc_curr();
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
    proc_t *curr_proc = proc_curr();
    usem_t *usem = proc_getusem(curr_proc, sem_id);
    if(usem == NULL) return -1;
    sem_p(&usem->sem);
    return 0;
}

int sys_sem_v(int sem_id) {
//  TODO(); // WEEK5-semaphore
    proc_t *curr_proc = proc_curr();
    usem_t *usem = proc_getusem(curr_proc, sem_id);
    if(usem == NULL) return -1;
    sem_v(&usem->sem);
    return 0;
}

int sys_sem_close(int sem_id) {
//  TODO(); // WEEK5-semaphore
    proc_t *curr_proc = proc_curr();
    usem_t *usem = proc_getusem(curr_proc, sem_id);
    if(usem == NULL) return -1;
    usem_close(usem);
    curr_proc->usems[sem_id] = NULL;

    return 0;
}

int sys_open(const char *path, int mode) {
  TODO(); // Lab3-1
}

int sys_close(int fd) {
  TODO(); // Lab3-1
}

int sys_dup(int fd) {
  TODO(); // Lab3-1
}

uint32_t sys_lseek(int fd, uint32_t off, int whence) {
  TODO(); // Lab3-1
}

int sys_fstat(int fd, struct stat *st) {
  TODO(); // Lab3-1
}

int sys_chdir(const char *path) {
  TODO(); // Lab3-2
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
  TODO();
}

int sys_join(int tid, void **retval) {
  TODO();
}

int sys_detach(int tid) {
  TODO();
}

int sys_kill(int pid) {
  TODO();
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
  TODO();
}

int sys_mkfifo(const char *path, int mode){
  TODO();
}

int sys_link(const char *oldpath, const char *newpath) {
  TODO();
}

int sys_symlink(const char *oldpath, const char *newpath) {
  TODO();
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
  // [SYS_spinlock_open] = sys_spinlock_open,
  // [SYS_spinlock_acquire] = sys_spinlock_acquire,
  // [SYS_spinlock_release] = sys_spinlock_release,
  // [SYS_spinlock_close] = sys_spinlock_close,
};
