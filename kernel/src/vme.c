#include "klib.h"
#include "vme.h"
#include "proc.h"

static TSS32 tss;

#define PAGE_ADDR_MASK 0xfffff000

typedef union free_page {
    union free_page *next;
    char buf[PGSIZE];
} page_t;

page_t *free_page_list;

static size_t pm_ref[PHY_MEM/PGSIZE];

void init_gdt() {
  static SegDesc gdt[NR_SEG];
  gdt[SEG_KCODE] = SEG32(STA_X | STA_R,   0,     0xffffffff, DPL_KERN);
  gdt[SEG_KDATA] = SEG32(STA_W,           0,     0xffffffff, DPL_KERN);
  gdt[SEG_UCODE] = SEG32(STA_X | STA_R,   0,     0xffffffff, DPL_USER);
  gdt[SEG_UDATA] = SEG32(STA_W,           0,     0xffffffff, DPL_USER);
  gdt[SEG_TSS]   = SEG16(STS_T32A,     &tss,  sizeof(tss)-1, DPL_KERN);
  set_gdt(gdt, sizeof(gdt[0]) * NR_SEG);
  set_tr(KSEL(SEG_TSS));
}

void set_tss(uint32_t ss0, uint32_t esp0) {
  tss.ss0 = ss0;
  tss.esp0 = esp0;
}

static PT kpt[PHY_MEM / PT_SIZE] __attribute__((used));

static PD kpd;
// WEEK3-virtual-memory

void init_page() {
  extern char end;
  panic_on((size_t)(&end) >= KER_MEM - PGSIZE, "Kernel too big (MLE)");
  static_assert(sizeof(PTE) == 4, "PTE must be 4 bytes");
  static_assert(sizeof(PDE) == 4, "PDE must be 4 bytes");
  static_assert(sizeof(PT) == PGSIZE, "PT must be one page");
  static_assert(sizeof(PD) == PGSIZE, "PD must be one page");


  // WEEK3-virtual-memory: init kpd and kpt, identity mapping of [0 (or 4096), PHY_MEM)
//  TODO();
  for(int i = 0; i < PHY_MEM / PT_SIZE; i++){
    kpd.pde[i].val = MAKE_PDE(&kpt[i], 1);
    for(int j = 0; j < NR_PTE; j++){
      uint32_t addr = (i << DIR_SHIFT) | (j << TBL_SHIFT);
      kpt[i].pte[j].val = MAKE_PTE(addr, 1);
    }
  }

  kpt[0].pte[0].val = 0;
  set_cr3(&kpd);
  set_cr0(get_cr0() | CR0_PG);

  // WEEK3-virtual-memory: init free memory at [KER_MEM, PHY_MEM), a heap for kernel
//  TODO();

  free_page_list = (page_t *)(0x00000000 | KER_MEM);
  page_t *curr = free_page_list;
  for(int i = 0; i < ((PHY_MEM - KER_MEM) / PGSIZE) - 1; i++){
    curr->next = (page_t *)((((i + 1) * PGSIZE) + KER_MEM) | 0x00000000);
    curr = curr->next;
  }
  curr->next = NULL;

  for(int i = 0; i < PHY_MEM/PGSIZE; i++){
    pm_ref[i] = 0;
  }
}

//void set_page_present(page_t *page, bool set_one){//my new func, need to test
////  uint32_t num = (((uint32_t)page) >> 12);
//  uint32_t pt_num = ADDR2DIR(page) & 0x1f;
//  uint32_t page_num = ADDR2TBL(page);
//  if(set_one){
////    kpd.pde[pt_num].present = 1;//todo
//    kpt[pt_num].pte[page_num].present = 1;
//  }else{
//    kpt[pt_num].pte[page_num].present = 0;
////    kpd.pde[pt_num].val = kpd.pde[pt_num].val & 0xfffffffe;
//    set_cr3(vm_curr());
//  }
//}

void *kalloc() {
  // WEEK3-virtual-memory: alloc a page from kernel heap, abort when heap empty
//  TODO();
  if(free_page_list == NULL){
    assert(0);
  }
  page_t *res = free_page_list;
  free_page_list = free_page_list->next;
//  for(int i = 0; i < PGSIZE / (sizeof(uint32_t)); i++){//包括前4个byte，全部初始化为0//todo:换成memset
//    uint32_t *ptr = ((uint32_t *)res) + i;
//    *ptr = 0;
//  }
  memset(res, 0, PGSIZE);
//  set_page_present(res, true);
  pm_ref[(size_t)res / PGSIZE] = 1;//todo:or++

  return res;
}

void kfree(void *ptr) {
  // WEEK3-virtual-memory: free a page to kernel heap
  // you can just do nothing :)
  // TODO();
    assert(PAGE_DOWN(ptr) >= KER_MEM && PAGE_DOWN(ptr) < PHY_MEM);
  page_t *free_page = (page_t *)PAGE_DOWN(ptr);

  if((--pm_ref[(size_t)free_page / PGSIZE]) > 0) return;

  memset(free_page, 0, PGSIZE);
  free_page->next = free_page_list;
  free_page_list = free_page;
//  set_page_present(free_page, false);
}

PD *vm_alloc() {
  // WEEK3-virtual-memory: alloc a new pgdir, map memory under PHY_MEM identityly
//  TODO();

  PD *pgdir = (PD *)kalloc();
  if (!pgdir) return NULL; /* kalloc 会 assert 的话这行通常不会触发 */
//    Log("%p is used to be a pgdir\n", (void *)pgdir);

  /* kalloc 已经把整页清零（本文件中 kalloc 实现如此），
     为保险起见可再次确保页清零： */
  // memset(pgdir, 0, PGSIZE);  // 如果内核能使用 memset 可启用

  /* 将 kernel 的 identity-mapping（也就是 init_page 中建立的 kpd/kpt）
     的低端 PDE 拷贝到新 pgdir。内核在 init_page 里使用的循环范围
     是：for (i = 0; i < PHY_MEM / PT_SIZE; i++) { ... }，因此这里也拷贝同样范围。 */
  int kernel_pde_count = PHY_MEM / PT_SIZE;
//  int pd_entries = PGSIZE / sizeof(PDE); /* 总 PDE 数（页目录条目数） */
//  if (kernel_pde_count > pd_entries) kernel_pde_count = pd_entries;

  for (int i = 0; i < kernel_pde_count; i++) {
    pgdir->pde[i].val = kpd.pde[i].val;
  }
  /* 剩下的 PDE 已被清零（表示尚未建立页表） */

  return pgdir;
}


void vm_teardown(PD *pgdir) {//proc_free's call and the 2nd call of sys_exec of this func have problem
  // WEEK3-virtual-memory: free all pages mapping above PHY_MEM in pgdir, then free itself
  // you can just do nothing :)
  //TODO();
//  return;
  if (pgdir == NULL) return;

  int kernel_pde_count = PHY_MEM / PT_SIZE;
  int pd_entries = PGSIZE / sizeof(PDE);
  uint32_t page_addr_mask = PAGE_ADDR_MASK;

  for (int i = kernel_pde_count; i < pd_entries; i++) {
    PDE *pde = &pgdir->pde[i];
    if ((pde->val & PTE_P) == 0) continue; /* 无页表 */

    PT *pt = (PT *)(pde->val & page_addr_mask);

    if (pt == NULL) {
        pde->present = 0;  // 清除这个无效的PDE
        continue;
    }

    uintptr_t pt_pa = (uintptr_t)pt;
    bool pt_is_alloced = (pt_pa >= ((uintptr_t)KER_MEM));

    /* 遍历该页表，释放每个存在的物理页 */
    for (int j = 0; j < NR_PTE; j++) {
      if (pt->pte[j].val & PTE_P) {
        PTE *pte = &pt->pte[j];
        uintptr_t pa = (uintptr_t)(pt->pte[j].val & page_addr_mask);

        if (pa >= (uintptr_t)KER_MEM && pa < PHY_MEM) {

          pte->val = 0;
          kfree((void *)pa);
        } else {
          pte->val = 0;
        }

      }
    }
    /* 释放该页表本身 */
    pde->val = 0;
    if (pt_is_alloced) {
      kfree((void *)pt_pa);
    }
  }



  /* 最后释放页目录页面 */
//  kfree((void *)pgdir);
  uintptr_t pgdir_pa = (uintptr_t)PAGE_DOWN(pgdir);
  if (pgdir_pa >= (uintptr_t)KER_MEM) {
    kfree((void *)pgdir_pa);
  } else {
  }
}

PD *vm_curr() {
  return (PD*)PAGE_DOWN(get_cr3());
}

PTE *vm_walkpte(PD *pgdir, size_t va, int prot) {
  // WEEK3-virtual-memory: return the pointer of PTE which match va
  // if not exist (PDE of va is empty) and prot&1, alloc PT and fill the PDE
  // if not exist (PDE of va is empty) and !(prot&1), return NULL
  // remember to let pde's prot |= prot, but not pte
  assert((prot & ~7) == 0);
//  TODO();
/* prot 只使用低 3 位（present/write/user） */

  /* 与文件中其它地方的位拆解保持一致（offset=12, tblIndex=10, dirIndex=5） */
  uint32_t pde_idx = ADDR2DIR(va);         /* dir index (5 bits, 0..31) */
  uint32_t pte_idx = ADDR2TBL(va);                /* table index (10 bits, 0..1023) */

  PDE *pde = &pgdir->pde[pde_idx];

  /* PDE 不存在 */
  if ((pde->val & PTE_P) == 0) {
    if ((prot & PTE_P) == 0) {
      /* 请求不创建页表，返回 NULL 表示没有映射 */
      return NULL;
    }
    /* 需要创建一个新的页表（PT） */
    PT *new_pt = (PT *)kalloc();
//    Log("%p is used to be a pt\n", (void *)new_pt);


    if (!new_pt) return NULL; /* kalloc 会断言，但仍检查 */
    /* kalloc 已经把新页清零；若不确定可 memset(new_pt,0,PGSIZE) */

    /* 把新页表放到 PDE 中：将 base 指向 new_pt 并设置 PDE 的 prot（至少 present） */
    pde->val = MAKE_PDE(new_pt, prot);
    /* 返回新页表中对应的 PTE 指针（内容目前为 0） */
    return &new_pt->pte[pte_idx];
  } else {
    /* PDE 存在：若调用者传入 prot != 0，可以把 PDE 的 prot |= prot （题目建议） */
    if (prot != 0) {
      pde->val |= prot;
    }
    /* 取得 PT 的虚拟地址（由于 identity-mapping，我们可直接从 PDE 的值取出 base） */
    PT *pt = (PT *)(pde->val & PAGE_ADDR_MASK);//掩码：高20位为1
    return &pt->pte[pte_idx];
  }
}

void *vm_walk(PD *pgdir, size_t va, int prot) {//todo:code by gpt, may need to be changed
  // WEEK3-virtual-memory: translate va to pa
  // if prot&1 and prot voilation ((pte->val & prot & 7) != prot), call vm_pgfault
  // if va is not mapped and !(prot&1), return NULL
//  TODO();
  /* prot is treated as permission mask to check against PTE low bits (PTE_P/PTE_W/PTE_U).
   * We interpret prot&1 (i.e. PTE_P bit) as "caller requests a pagefault on missing mapping / violation".
   */

  /* 1) find the PTE pointer for va, do NOT force creation (prot == 0 means don't create) */
  PTE *pte = vm_walkpte(pgdir, va, 0); /* pass prot=0 so we don't allocate PTs here */
  /* If pte == NULL -> no page table (hence no mapping) */
  if (pte == NULL || (pte->val & PTE_P) == 0) {//pde不存在or pte不存在
    return NULL;
  }

  /* 2) pte is present; check permission bits.
   * We consider permission violation if any requested bit in 'prot' (within low 3 bits)
   * is not provided by pte->val.
   */
//  uint32_t pte_flags = pte->val & 0x7U;      /* low 3 bits: PTE_P,PTE_W,PTE_U */
//  uint32_t want = prot & 0x7U;

//  if ((pte_flags & want) != want) {//todo
//    /* permission violation */
//    if (prot & PTE_P) {
//      /* caller requested to fault on violations */
//      vm_pgfault(va, /* errcode: you can encode want/pte_flags here */ 0);
//      return NULL;
//    } else {
//      /* caller doesn't want a fault — return NULL as "not accessible" */
//      return NULL;
//    }
//  }

  /* 3) translation ok: build physical address from pte->val and page offset */
  uintptr_t pa_base = (uintptr_t)(pte->val & PAGE_ADDR_MASK); /* page-aligned physical base */
  uintptr_t pa = pa_base | (uintptr_t)ADDR2OFF(va);

  return (void *)pa;
}

void vm_map(PD *pgdir, size_t va, size_t len, int prot) {
  // WEEK3-virtual-memory: map [PAGE_DOWN(va), PAGE_UP(va+len)) at pgdir, with prot
  // if you have already mapped pages, just let pte->prot |= prot
  assert(prot & PTE_P);
  assert((prot & ~7) == 0);
  size_t start = PAGE_DOWN(va);
  size_t end = PAGE_UP(va + len);
  assert(end >= start);

//  TODO();

  for (size_t a = start; a < end; a += PGSIZE) {
    PTE *pte = vm_walkpte(pgdir, a, prot); /* prot 包含 PTE_P，所以会创建 PT（若不存在） */
    if (pte == NULL) {
      /* 理论上不应到这儿（因为 prot 包含 PTE_P），但保险处理 */
      continue;
    }
    if (pte->val & PTE_P) {
      /* 已经映射：如果想合并 prot（例如增加可写/用户位），则 OR 掉 */
      pte->val |= prot;
      continue;
    }
    /* 分配一页物理内存并建立映射 */
    page_t *pp = (page_t *)kalloc();

    if (!pp) {
      /* 若内存耗尽：简单处理为断言/停止；更健全的实现应回滚已映射的页。 */
      assert(0);
    }
    /* kalloc 返回的指针在 identity 环境下可直接作为物理地址写入 PTE */
    pte->val = MAKE_PTE((uintptr_t)pp, prot);
    pte->cow = pte->read_write;
  }
}

void vm_unmap(PD *pgdir, size_t va, size_t len) {
  // WEEK3-virtual-memory: unmap and free [va, va+len) at pgdir
  // you can just do nothing :)
  assert(ADDR2OFF(va) == 0);
  assert(ADDR2OFF(len) == 0);
  //TODO();

  size_t start = PAGE_DOWN(va);
  size_t end = PAGE_UP(va + len);
  assert(end >= start);

  for (size_t a = start; a < end; a += PGSIZE) {
    PTE *pte = vm_walkpte(pgdir, a, 0); /* prot==0：若 PDE 不存在则返回 NULL（跳过） */
    if (pte == NULL) continue;
    if ((pte->val & PTE_P) == 0) continue;

    /* 取出物理页地址并释放（kfree 将内核的 free-list 更新） */
    uintptr_t pa = (uintptr_t)(pte->val & PAGE_ADDR_MASK);
    /* 清除 user 页目录里的 PTE（断开映射） */
    pte->val = 0;

    /* 将物理页放回内核空闲页链表（注意：kfree 也会更新 kernel 对应的 kpt present bit） */
    kfree((void *)pa);
  }

  if (pgdir == vm_curr()) {
    /* 刷新 TLB（题目提醒：必要时刷新） */
    set_cr3(vm_curr());
  }
}

void vm_copycurr(PD *pgdir) {
  // WEEK4-process-api: copy memory mapped in curr pd to pgdir
//  TODO();
    PD *curr = vm_curr();
//    for(size_t va = PHY_MEM; va < USR_MEM; va += PGSIZE){
//        PTE *pte = vm_walkpte(curr, va, 0);
//        if(pte == NULL || ((pte->val & PTE_P) == 0)) continue;
//        int prot = (int)(pte->val & 0x7);
//        vm_map(pgdir, va, PGSIZE, prot);
//        void *pa_curr = PTE2PG(*pte);
//
//        void *pa_pgdir = vm_walk(pgdir, va, prot);
//
//        memcpy(pa_pgdir, pa_curr, PGSIZE);
//
//    }

    for(size_t va = PHY_MEM; va < USR_MEM; va += PGSIZE){
        PTE *pte = vm_walkpte(curr, va, 0);
        if(pte == NULL || ((pte->val & PTE_P) == 0)) continue;
        int prot = (int)(pte->val & 0x7);
        pte->val &= ~PTE_W;

        PTE *new_pte = vm_walkpte(pgdir, va, prot);
        if(new_pte == NULL) panic("error: no more phy mem");
        new_pte->val = pte->val;

        uintptr_t pa = pte->val & PAGE_ADDR_MASK;
        pm_ref[pa / PGSIZE]++;

    }

    /* 遍历共享内存区：USR_MEM ~ VIR_MEM */
    for (size_t va = USR_MEM; va < VIR_MEM; va += PGSIZE) {
        PTE *pte_old = vm_walkpte(curr, va, 0);
        if (pte_old == NULL) continue;
        if (!(pte_old->val & PTE_P)) continue;

        /* 当前父进程在 va 有映射 */
        uintptr_t pa = (uintptr_t)(pte_old->val & PAGE_ADDR_MASK);
        size_t idx = pa / PGSIZE;
        assert(pm_ref[idx] > 0);//判断父进程已经使用了该页
        pm_ref[idx]++;

        /* 在子进程中建立相同映射 */
        PTE *pte_new = vm_walkpte(pgdir, va, (int)pte_old->val & 0x7 /* prot bits */);
        assert(pte_new != NULL);
        /* 直接设置 PTE 指向同一物理页 */
        pte_new->val = MAKE_PTE(pa, pte_old->val & 0x7);
    }
}

void vm_pgfault(size_t va, int errcode) {
  PD *pg_curr = vm_curr();
  if(!(errcode & 0x2)) goto bad;
  PTE *pte = vm_walkpte(pg_curr, va, 0);
  if(/*(errcode & 0x2) &&*/ (pte != NULL && pte->present != 0) && pte->cow == 1 && pte->read_write == 0){
    pte->read_write = 1;
    uintptr_t pa = pte->val & PAGE_ADDR_MASK;
    if(pm_ref[pa / PGSIZE] > 1){
      page_t *new_pa = kalloc();
      memcpy(new_pa, (void *)pa, PGSIZE);
      pte->val = (pte->val & (~PAGE_ADDR_MASK)) | ((uintptr_t)new_pa & PAGE_ADDR_MASK);
    }

    uint32_t pde_idx = ADDR2DIR(va);
    pg_curr->pde[pde_idx].val |= PTE_W;

    set_cr3(vm_curr());
    return;
  }
bad:
  printf("pagefault @ 0x%p, errcode = %d\n", va, errcode);
  panic("pgfault");
}

// For WEEK12-network
void *mmio_map_region(uint32_t pa, uint32_t size){ 
  // WEEK12-network
  // Reserve size bytes in the DEVSPACE region. 
  // Return the base of the reserved region.  size does *not*
  // have to be multiple of PGSIZE. 
  return (void*)pa;
}
