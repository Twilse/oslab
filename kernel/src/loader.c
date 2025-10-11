#include "klib.h"
#include "vme.h"
#include "cte.h"
#include "loader.h"
#include "disk.h"
#include "fs.h"
#include <elf.h>

uint32_t load_elf(PD *pgdir, const char *name) {
  Elf32_Ehdr elf;
  Elf32_Phdr ph;
  inode_t *inode = iopen(name, TYPE_NONE);
  if (!inode) return -1;
  iread(inode, 0, &elf, sizeof(elf));
  if (*(uint32_t*)(&elf) != 0x464c457f) { // check ELF magic number
    iclose(inode);
    return -1;
  }

  // WEEK3-virtual-memory: Restore cr3 for convenient loading

  for (int i = 0; i < elf.e_phnum; ++i) {
    iread(inode, elf.e_phoff + i * sizeof(ph), &ph, sizeof(ph));
    if (ph.p_type == PT_LOAD) {
      // WEEK1: Load segment to physical memory
      // TODO();
//        uint32_t length = (uint32_t)(ph.p_filesz);
//        uint32_t off = (uint32_t)(ph.p_offset);
//        void *buf = (void *) ph.p_vaddr;
//        iread(inode, off, buf, length);
//        uint32_t limit = (uint32_t)(ph.p_memsz);
//        if(length < limit){
//            memset(buf + length, 0, limit - length);
//        }

      // WEEK3-virtual-memory: Load segment to virtual memory
      // TODO();
      int prot;
      uint32_t start = ph.p_vaddr;
      uint32_t len = (uint32_t)(ph.p_memsz);

      if((ph.p_flags & PF_W) != 0){
          prot = 7;
      }else{
          prot = 5;
      }
      vm_map(pgdir, start, len, prot);
    }
  }
  
  // TODO: WEEK3-virtual-memory alloc stack memory in pgdir
  // WEEK3-virtual-memory: reset cr3

  /* Map user stack: [USR_MEM - PGSIZE, USR_MEM) with RW user permissions */
  vm_map(pgdir, USR_MEM - PGSIZE, PGSIZE, PTE_P | PTE_W | PTE_U);

/* ------------------------
     Second pass: switch to pgdir and load segment contents into virtual addresses
     (switch CR3 so that writes to virtual addresses go through pgdir's mappings)
     ------------------------ */

  PD *old_pd = vm_curr();        /* save current page directory */
  set_cr3(pgdir);                /* activate target page directory */

/* Now that pgdir is active, we can write directly to ph.p_vaddr (virtual addresses) */
  for (int i = 0; i < elf.e_phnum; ++i) {
    iread(inode, elf.e_phoff + i * sizeof(ph), &ph, sizeof(ph));
    if (ph.p_type != PT_LOAD) continue;

    uint32_t len = (uint32_t)ph.p_filesz;
    uint32_t limit  = (uint32_t)ph.p_memsz;
    uint32_t buf  = (uint32_t)ph.p_vaddr;
    uint32_t off = (uint32_t)ph.p_offset;

    /* Read file bytes into the virtual address (maybe unaligned to page) */
    if (len > 0) {
        iread(inode, off, (void *)buf, len);
    }

    /* Zero the rest (bss) if limit > len */
    if (limit > len) {
        memset((void *)(buf + len), 0, limit - len);
    }
  }

/* restore original page directory */
  set_cr3(old_pd);


  iclose(inode);
  return elf.e_entry;
}

#define MAX_ARGS_NUM 31

uint32_t load_arg(PD *pgdir, char *const argv[]) {
//    Log("start loading args");
  // WEEK2: Load argv to user stack directly in physical address
//  char *stack_top = (char *)(KER_MEM - 2 * PGSIZE); // (char*)vm_walk(pgdir, USR_MEM - PGSIZE, 7) + PGSIZE;
   char *stack_top = (char*)vm_walk(pgdir, USR_MEM - PGSIZE, 7) + PGSIZE; // change to me in WEEK3-virtual-memory

    /* DEBUG: basic stack page info */
//    char *stack_page_phys = (char*)vm_walk(pgdir, USR_MEM - PGSIZE, 7);
//    if (!stack_page_phys) {
////        Log("DEBUG load_arg: stack page not mapped for pgdir %p\n", pgdir);
//    } else {
////        Log("DEBUG load_arg: stack_page_phys=%p, stack_top_initial=%p, user_stack_va=0x%08x\n",
////               stack_page_phys, stack_top, (unsigned) (USR_MEM - PGSIZE));
//    }

  size_t argv_va[MAX_ARGS_NUM + 1];
  int argc;
  for (argc = 0; argv && argv[argc]; ++argc) {
    assert(argc < MAX_ARGS_NUM);
    // WEEK2-interrupt: push the string of argv[argc] to stack, record its va to argv_va[argc]
    // WEEK3-virtual-memory: start virtual memory mechanism
//    TODO();
    int len = (int)strlen(argv[argc]);
    stack_top -= len + 1;
    strcpy(stack_top, argv[argc]);
//    argv_va[argc] = (uint32_t)stack_top;
    argv_va[argc] = USR_MEM - PGSIZE + ADDR2OFF(stack_top);
  }
  argv_va[argc] = 0; // set last argv NULL
  stack_top -= ADDR2OFF(stack_top) % 4; // align to 4 bytes
  for (int i = argc; i >= 0; --i) {
    // push the address of argv_va[argc] to stack to make argv array
    stack_top -= sizeof(size_t);
    *(size_t*)stack_top = argv_va[i];
  }

  // WEEK2-interrupt: push the address of the argv array as argument for _start
//  TODO();
//  size_t *argv_ptr = (size_t *)stack_top;
  size_t *argv_ptr = (size_t *)(USR_MEM - PGSIZE + ADDR2OFF(stack_top));
  stack_top -= 4;

  *(size_t **)stack_top = argv_ptr;
   
  // WEEK3-virtual-memory: start virtual memory mechanism
  
  // push argc as argument for _start
  stack_top -= sizeof(size_t);
  *(size_t*)stack_top = argc;
  stack_top -= sizeof(size_t); // a hole for return value (useless but necessary)
  return USR_MEM - PGSIZE + ADDR2OFF(stack_top); // change to me in WEEK3-virtual-memory
}

int load_user(PD *pgdir, Context *ctx, const char *name, char *const argv[]) {
//debug
//    printf("load_user: starting to load %s\n", name);
//
//    // 打印参数
//    if (argv) {
//        for (int i = 0; argv[i]; i++) {
//            printf("load_user: argv[%d] = %s\n", i, argv[i]);
//        }
//    }
    //end
  size_t eip = load_elf(pgdir, name);
  if (eip == -1) return -1;
  ctx->cs = USEL(SEG_UCODE);
  ctx->ds = USEL(SEG_UDATA);
  ctx->eip = eip;
  // TODO: WEEK2 init ctx->ss and esp
  // TODO: WEEK2 load arguments

  ctx->ss = USEL(SEG_UDATA);
  ctx->esp = load_arg(pgdir, argv);

  ctx->eflags = 0x202; // TODO: WEEK2-interrupt change me to 0x202
  return 0;
}
