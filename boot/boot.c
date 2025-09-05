#include "boot.h"
#include <assert.h>

// DO NOT DEFINE ANY NON-LOCAL VARIBLE!

void load_kernel() {
  // comment us in WEEK-1-os-start.
//  char hello[] = {'\n', 'h', 'e', 'l', 'l', 'o', '\n', 0};
//  putstr(hello);
//  while (1) ;
  // remove both lines above before write codes below
  Elf32_Ehdr *elf = (void *)0x8000;
  copy_from_disk(elf, 255 * SECTSIZE, SECTSIZE);
  Elf32_Phdr *ph, *eph;
  ph = (void*)((uint32_t)elf + elf->e_phoff);
  eph = ph + elf->e_phnum;
  for (; ph < eph; ph++) {
    if (ph->p_type == PT_LOAD) {
      // TODO: Week 1, Load kernel and jump
//      TODO();
        void* src = (void *)(0x8000 + ph->p_offset);
        uint32_t length = (uint32_t)(ph->p_filesz);
        void* dest = (void *)(ph->p_vaddr);
        memcpy(dest, src, length);
        uint32_t limit = (uint32_t)(ph->p_memsz);
        if(length < limit){
            memset(dest + length, 0, limit - length);
        }
//        break;
    }
  }
  uint32_t entry = elf->e_entry; // change me in WEEK1-os-start
  ((void(*)())entry)();
}
