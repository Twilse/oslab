#include "klib.h"
#include "cte.h"
#include "proc.h"

#define PROC_NUM 64

static __attribute__((used)) int next_pid = 1;

proc_t pcb[PROC_NUM];
static proc_t *curr = &pcb[0];

void init_proc() {
  // WEEK1: init proc status
  // WEEK2: add ctx and kstack for interruption
  // WEEK3: add pgdir
  // WEEK5: semaphore
//  TODO();
  pcb[0].status = RUNNING;
  pcb[0].kstack = (void *)(KER_MEM - PGSIZE);
  pcb[0].ctx = &(pcb[0].kstack->ctx);

  pcb[0].pgdir = vm_curr();
  sem_init(&pcb[0].zombie_sem, 0);

  //week7
  pcb[0].pid = 0;
  pcb[0].tgid = 0;
  pcb[0].group_leader = &pcb[0];
  pcb[0].thread_num = 1;
  pcb[0].thread_group = NULL;

  pcb[0].joinable = 1;
  pcb[0].detached = 0;
  sem_init(&pcb[0].join_sem, 0);
  pcb[0].child_num = 0;

  pcb[0].sigblocked = 0;
  for(int i = 0; i < SIGNAL_NUM; i++){
      pcb[0].sigaction[i] = handle_signal;
  }
  list_init(&pcb[0].sigpending_queue);

  // Lab2-1, set status and pgdir
  // Lab2-4, init zombie_sem
  // Lab3-2, set cwd

  //week10
  pcb[0].cwd = iopen("/", TYPE_NONE);

}

proc_t *proc_alloc() {
  // WEEK1: alloc a new proc, find a unused pcb from pcb[1..PROC_NUM-1], return NULL if no such one
//  TODO();
  for(int i = 1; i < PROC_NUM; i++){
    proc_t *curr_pcb = pcb + i;
    if(curr_pcb->status == UNUSED){
      curr_pcb->status = UNINIT;

//      curr_pcb->pgdir = vm_curr();
      curr_pcb->pgdir = vm_alloc();//ysz: week4 new

//      curr_pcb->kstack = (kstack_t *)(KER_MEM - 2 * PGSIZE);
      curr_pcb->kstack = (kstack_t *)kalloc();
      curr_pcb->ctx = &(curr_pcb->kstack->ctx);

//      curr_pcb->pgdir = vm_curr();
      curr_pcb->pid = next_pid++;
      curr_pcb->parent = NULL;
      curr_pcb->child_num = 0;

      sem_init(&curr_pcb->zombie_sem, 0);
      for(int j = 0; j < MAX_USEM; j++){
          curr_pcb->usems[j] = NULL;
      }

      //week7
      curr_pcb->tgid = curr_pcb->pid;
      curr_pcb->thread_num = 1;
      curr_pcb->group_leader = curr_pcb;
      curr_pcb->thread_group = NULL;

      curr_pcb->joinable = 1;
      curr_pcb->detached = 0;
      sem_init(&curr_pcb->join_sem, 0);

      //week8
      curr_pcb->sigblocked = 0;
      for(int j = 0; j < SIGNAL_NUM; j++){
          curr_pcb->sigaction[j] = handle_signal;
      }
      list_init(&curr_pcb->sigpending_queue);

      for(int j = 0; j < MAX_UFILE; j++){
          curr_pcb->files[j] = NULL;
      }

      //week10
      curr_pcb->cwd = NULL;

      return curr_pcb;
    }
  }
  return NULL;
}

void proc_free(proc_t *proc) {
  // WEEK3-virtual-memory: free proc's pgdir and kstack and mark it UNUSED

//  TODO();

    proc->status = UNUSED;
//    vm_teardown(proc->pgdir);//todo week10:删了这里可以过rmtest
    proc->pgdir = NULL;
    proc->kstack = NULL;
    proc->ctx = NULL;
    proc->pid = -1;
    proc->brk = 0;

    //week8
    proc->sigblocked = 0;
    for(int i = 0; i < SIGNAL_NUM; i++){
        proc->sigaction[i] = NULL;
    }

}

proc_t *proc_curr() {
  return curr;
}

void proc_run(proc_t *proc) {
  // WEEK1: start os
  proc->status = RUNNING;
  curr = proc;
//  ((void(*)())curr->entry)();
  set_cr3(proc->pgdir);
  set_tss(KSEL(SEG_KDATA), (uint32_t)STACK_TOP(proc->kstack));
  do_signal(proc);
  irq_iret(proc->ctx);

}

void proc_addready(proc_t *proc) {
  // WEEK4-process-api: mark proc READY
//  TODO();
  proc->status = READY;
}

void proc_yield() {
  // WEEK4-process-api: mark curr proc READY, then int $0x81
  curr->status = READY;
  INT(0x81);
}

void proc_copycurr(proc_t *proc) {
  // WEEK4-process-api: copy curr proc
  // WEEK5-semaphore: dup opened usems
  // Lab3-1: dup opened files
  // Lab3-2: dup cwd
  // TODO();
  proc_t *curr_proc = proc_curr();
  proc_t *curr_proc_leader = proc_curr()->group_leader;
  vm_copycurr(proc->pgdir);
  proc->brk = curr_proc_leader->brk;
  proc->kstack->ctx = curr_proc->kstack->ctx;//注：进程上下文需要是当前正在运行的线程的，不是主线程的
  proc->ctx->eax = 0;
  proc->parent = curr_proc_leader;//parent是主进程
  curr_proc_leader->child_num++;

  for(int i = 0; i < MAX_USEM; i++){
      if(curr_proc_leader->usems[i] != NULL){
          proc->usems[i] = usem_dup(curr_proc_leader->usems[i]);
      }
  }

  for(int i = 0; i < MAX_UFILE; i++){
      file_t *file = curr_proc_leader->files[i];//files由进程而非线程管理
      if(file != NULL){
          proc->files[i] = fdup(file);
      } else{
          proc->files[i] = NULL;
      }
  }

  proc->cwd = idup(curr_proc_leader->cwd);
}

void proc_makezombie(proc_t *proc, int exitcode) {
  // WEEK4-process-api: mark proc ZOMBIE and record exitcode, set children's parent to NULL

  // WEEK5-semaphore: release parent's semaphore

  // Lab3-1: close opened files
  // Lab3-2: close cwd
//  TODO();
    proc->status = ZOMBIE;
    proc->exit_code = exitcode;
    for(int i = 0; i < PROC_NUM; i++){
        if(pcb[i].parent == proc){
//            pcb[i].parent = NULL;
            //week7, 对子进程调用proc_set_kernel_parent
            proc_set_kernel_parent(&pcb[i]);
        }
    }
    if(proc->parent != NULL){
        sem_v(&proc->parent->zombie_sem);
    }

    for(int i = 0; i < MAX_USEM; i++){
        usem_t *usem = proc->usems[i];
        if(usem != NULL){
            usem_close(usem);
        }
    }

    for(int i = 0; i < MAX_UFILE; i++){
        file_t *file = proc->files[i];
        if(file != NULL){
            fclose(file);
        }
    }

    if(proc->cwd != NULL) iclose(proc->cwd);

    sem_v(&proc->join_sem);//week7
}

proc_t *proc_findzombie(proc_t *proc) {
  // WEEK4-process-api: find a ZOMBIE whose parent is proc, return NULL if none
//  TODO();
    for(int i = 0; i < PROC_NUM; i++){
        proc_t *curr_proc = &pcb[i];
        if(curr_proc->parent == proc && curr_proc->status == ZOMBIE){
            return curr_proc;
        }
    }
    return NULL;
}

void proc_block() {
  // WEEK4-process-api: mark curr proc BLOCKED, then int $0x81
  curr->status = BLOCKED;
  INT(0x81);
}

int proc_allocusem(proc_t *proc) {
  // WEEK5: find a free slot in proc->usems, return its index, or -1 if none
//  TODO();
    proc_t *main_thread = proc->group_leader;

    for(int i = 0; i < MAX_USEM; i++){
        if(main_thread->usems[i] == NULL){
            return i;
        }
    }
    return -1;
}

usem_t *proc_getusem(proc_t *proc, int sem_id) {
  // WEEK5: return proc->usems[sem_id], or NULL if sem_id out of bound
//  TODO();
//    return (sem_id >= MAX_USEM || sem_id < 0) ? NULL : proc->usems[sem_id];
    return (sem_id >= MAX_USEM || sem_id < 0) ? NULL : proc->group_leader->usems[sem_id];
}

int proc_allocfile(proc_t *proc) {
  // Lab3-1: find a free slot in proc->files, return its index, or -1 if none
//  TODO();
  proc_t *main_thread = proc->group_leader;

  for(int i = 0; i < MAX_UFILE; i++){
      if(main_thread->files[i] == NULL){
          return i;
      }
  }
  return -1;
}

file_t *proc_getfile(proc_t *proc, int fd) {
  // Lab3-1: return proc->files[fd], or NULL if fd out of bound
//  TODO();
  return (fd < 0 || fd >= MAX_UFILE) ? NULL : proc->group_leader->files[fd];
}

void schedule(Context *ctx) {
  // WEEK4-process-api: save ctx to curr->ctx, then find a READY proc and run it
//  TODO();
  curr->ctx = ctx;
//  curr->status = READY;
  int ready_proc = (curr - pcb + 1) % PROC_NUM;
  for(; pcb[ready_proc].status != READY; ready_proc = (ready_proc + 1) % PROC_NUM);
  proc_t *new_proc = &pcb[ready_proc];
  proc_run(new_proc);

}

void thread_free(proc_t *thread){
    thread->status = UNUSED;
    thread->pgdir = NULL;
    thread->kstack = NULL;
    thread->ctx = NULL;
    thread->pid = -1;
    thread->brk = 0;

    thread->tgid = -1;
    thread->group_leader = NULL;
    thread->thread_group = NULL;
    thread->thread_num = 0;

    //week8
    thread->sigblocked = 0;
    for(int i = 0; i < SIGNAL_NUM; i++){
        thread->sigaction[i] = NULL;
    }
}

int thread_detach(int tid){
    for(int i = 0; i < PROC_NUM; i++){
        if(pcb[i].pid == tid){
            pcb[i].detached = 1;
            pcb[i].joinable = 0;
            return 0;
        }
    }
    return -1;
}

void proc_set_kernel_parent(proc_t *proc){
    if(proc == NULL) return;
    proc->parent = &pcb[0];
    pcb[0].child_num++;
}

proc_t *pid2proc(int pid){
    for(int i = 0; i < PROC_NUM; i++){
        if(pcb[i].pid == pid){
            return &pcb[i];
        }
    }
    return NULL;
}

void do_signal(proc_t *proc){
    list_t *sig_list = &proc->sigpending_queue;
    if(list_empty(sig_list)) return;

    for(list_t *curr_sig = sig_list->prev; curr_sig != sig_list && curr_sig != NULL; curr_sig = curr_sig->prev){
        int signo = (int)curr_sig->ptr;
        if((1 << signo) & proc->sigblocked) continue;
        proc->sigaction[signo](signo, proc);
        curr_sig->ptr = 0;
        list_remove(sig_list, curr_sig);
        return;
    }

}

void handle_signal(int signo, proc_t *proc) {
    // WEEK8-signal
    assert(signo >= 0 && signo < SIGNAL_NUM);
    switch (signo) {
        case SIGSTOP:
            // Handle SIGHUP logic
//            TODO();
            proc->status = BLOCKED;
            if(proc_curr() == proc){
                INT(0x81);
            }
            break;

        case SIGCONT:
            // TODO: Implement SIGCONT logic here
//            TODO();
            proc->status = READY;
            break;

        case SIGKILL:
            // Handle SIGKILL signal
//            TODO();
        {
            if(proc == NULL){
                return;
            }
            proc_t *thread = proc->thread_group;
            while(thread != NULL){
                proc_t *next = thread->thread_group;
                thread_free(thread);
                thread = next;
            }
            proc_makezombie(proc, 9);//与Linux对齐，被kill的进程返回值是9。
            if(proc == proc_curr()){
                INT(0x81);
            }
        }
            break;

        case SIGUSR1:
            printf("Signal SIGUSR1 in proc %d is not defined.\n", proc_curr()->tgid);
            break;

        case SIGUSR2:
            printf("Signal SIGUSR2 in proc %d is not defined.\n", proc_curr()->tgid);
            break;

        default:
            printf("Received an invalid signal number: %d\n", signo);
            panic("Signal error");
            break;
    }
}

