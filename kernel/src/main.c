#include "klib.h"
#include "serial.h"
#include "vme.h"
#include "cte.h"
#include "loader.h"
#include "fs.h"
#include "proc.h"
#include "timer.h"
#include "dev.h"

void init_user_and_go();

int main() {
  init_gdt();
  init_serial();
  init_fs();
  init_page(); // uncomment me at WEEK3-virtual-memory
  init_cte(); // uncomment me at WEEK2-interrupt
  init_timer(); // uncomment me at WEEK2-interrupt
  init_proc(); // uncomment me at WEEK1-os-start
  //init_dev(); // uncomment me at Lab3-1
  printf("Hello from OS!\n");
  init_user_and_go();
  panic("should never come back");
}

void init_user_and_go() {
  // WEEK1: ((void(*)())eip)();
//  uint32_t eip = load_elf(NULL, "loaduser");//week1
//  uint32_t eip = load_elf(NULL, "iotest");//week2
//  proc_t* proc = proc_alloc();
//  proc->entry = eip;
//  assert(eip != -1);
//  proc_run(proc);
  // WEEK2: interrupt
//  PD *pgdir = NULL;
//week4 old
//  proc_t *proc = proc_alloc();
//  assert(proc);
//  // 1. without args
//  char *argv[] = {"sh1", NULL};//week2 argv[]
//  assert(load_user(proc->pgdir, proc->ctx, "sh1", argv) == 0);
////  proc_run(proc);
//
//  proc_addready(proc);
//  while(1) {
//    proc_yield();
//  }
//    while (1) sti();
//  sti();
//  while (1) proc_yield();
//week4 old end
//    proc_t *proc = proc_alloc();
//    assert(proc);
//    char *argv[] = {"ping2", "114514", NULL};
//    assert(load_user(proc->pgdir, proc->ctx, "ping2", argv) == 0);
//    proc_addready(proc);
//
//    proc = proc_alloc();
//    assert(proc);
//    argv[1] = "1919810";//todo
//    assert(load_user(proc->pgdir, proc->ctx, "ping2", argv) == 0);
//    proc_addready(proc);
//
////    while (1) proc_yield();
////    sti();
//    while (1) sti();

    proc_t *proc = proc_alloc();
    assert(proc);
    char *argv[] = {"sh", NULL};
    assert(load_user(proc->pgdir, proc->ctx, "sh", argv) == 0);
    proc_addready(proc);

//    while (1) proc_yield();
//    sti();
    while (1) sti();


}
