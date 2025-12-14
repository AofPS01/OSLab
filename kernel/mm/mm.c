#include <os/mm.h>
#include <printk.h>

// NOTE: A/C-core
static ptr_t kernMemCurr = FREEMEM_KERNEL;
pgctrl_t ctrld_pg[MAX_FREE_PAGE]; // pages under control
list_head freepages_head;

ptr_t allocPage(int numPage) { // 从自由内存池中分配连续的 numPage 个 4K 页
    // align PAGE_SIZE
    ptr_t ret = ROUND(kernMemCurr, PAGE_SIZE);
    kernMemCurr = ret + numPage * PAGE_SIZE;
    return ret;
}

void init_pages_lists() {
    INIT_LIST_HEAD(&freepages_head);
    // 初始化空闲页链表
    for (int i = 0; i < MAX_FREE_PAGE; i++) {
        ctrld_pg[i].kva = FREEMEM_KERNEL + i * PAGE_SIZE;
        list_add_tail(&ctrld_pg[i].list, &freepages_head); // 加入空闲链表
    }
}

// ptr_t alloc(){

// }

static inline void print_va_at_pgdir(uintptr_t va, uintptr_t pgdir_va) {
    va &= VA_MASK;
    uint64_t vpn2 = va >> (NORMAL_PAGE_SHIFT + PPN_BITS + PPN_BITS);
    uint64_t vpn1 = (vpn2 << PPN_BITS) ^ (va >> (NORMAL_PAGE_SHIFT + PPN_BITS));
    uint64_t vpn0 = (vpn2 << (PPN_BITS + PPN_BITS)) ^ (vpn1 << PPN_BITS) ^ (va >> (NORMAL_PAGE_SHIFT));

    printl("va    %lx\n", va);
    printl("vpn2  %lx\n", vpn2);
    printl("vpn1  %lx\n", vpn1);
    printl("vpn0  %lx\n", vpn0);

    PTE *pgd = (PTE *)pgdir_va;
    if (!get_attribute(pgd[vpn2], _PAGE_PRESENT)) {
        // no such entry
        printl("pgd[vpn2] invalid!\n");
        return;
    } else if (get_attribute(pgd[vpn2], _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC)) {
        // pa found
        printl("pgd[vpn2] found pa %lx!\n",
               get_pa(pgd[vpn2]) + (va & ((1lu << NORMAL_PAGE_SHIFT) - 1)));
        return;
    }

    PTE *pmd = (PTE *)pa2kva(get_pa(pgd[vpn2]));
    if (!get_attribute(pmd[vpn1], _PAGE_PRESENT)) {
        // no such entry
        printl("pmd[vpn1] invalid!\n");
        return;
    } else if (get_attribute(pmd[vpn1], _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC)) {
        // pa found
        printl("pmd[vpn1] found pa %lx!\n",
               get_pa(pmd[vpn1]) + (va & ((1lu << NORMAL_PAGE_SHIFT) - 1)));
        return;
    }

    PTE *pte = (PTE *)pa2kva(get_pa(pmd[vpn1]));
    if (!get_attribute(pte[vpn0], _PAGE_PRESENT)) {
        // no such entry
        printl("pte[vpn0] invalid!\n");
        return;
    } else if (get_attribute(pte[vpn0], _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC)) {
        // pa found
        printl("pte[vpn0] found pa %lx!\n",
               get_pa(pte[vpn0]) + (va & ((1lu << NORMAL_PAGE_SHIFT) - 1)));
        return;
    }

    return;
}

// NOTE: Only need for S-core to alloc 2MB large page
#ifdef S_CORE
static ptr_t largePageMemCurr = LARGE_PAGE_FREEMEM;
ptr_t allocLargePage(int numPage) {
    // align LARGE_PAGE_SIZE
    ptr_t ret = ROUND(largePageMemCurr, LARGE_PAGE_SIZE);
    largePageMemCurr = ret + numPage * LARGE_PAGE_SIZE;
    return ret;
}
#endif

void freePage(ptr_t baseAddr) {
    // TODO [P4-task1] (design you 'freePage' here if you need):
}

void *kmalloc(size_t size) {
    // TODO [P4-task1] (design you 'kmalloc' here if you need):
    return NULL;
}

/* this is used for mapping kernel virtual address into user page table */
void share_pgtable(uintptr_t dest_pgdir, uintptr_t src_pgdir) {
    // TODO [P4-task1] share_pgtable:
    uintptr_t kva = pa2kva(PGDIR_PA); // kva = 0xffff_ffc0_5xxx_xxxx
    kva &= VA_MASK;
    uint64_t vpn2 = kva >> (NORMAL_PAGE_SHIFT + PPN_BITS + PPN_BITS) & VPN_MASK;

    ((PTE *)dest_pgdir)[vpn2] = ((PTE *)src_pgdir)[vpn2];
}

/* allocate physical page for `va`, mapping it into `pgdir`,
   return the kernel virtual address for the page
   */
uintptr_t alloc_page_helper(uintptr_t va, pcb_t *pcb) {
    // TODO [P4-task1] alloc_page_helper:
    printl("[IN alloc_page_helper]\n");
    va &= VA_MASK;
    uint64_t vpn2 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS + PPN_BITS)) & VPN_MASK;
    uint64_t vpn1 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS)) & VPN_MASK;
    uint64_t vpn0 = (va >> NORMAL_PAGE_SHIFT) & VPN_MASK;

    PTE *pagedir2 = (PTE *)pcb->pgdir;
    if (!get_attribute(pagedir2[vpn2], _PAGE_PRESENT)) {
        // alloc a new L2 page directory
        set_pfn(&pagedir2[vpn2], kva2pa(allocPage(1)) >> NORMAL_PAGE_SHIFT);
        set_attribute(&pagedir2[vpn2], _PAGE_PRESENT); // 对非叶子页表项，只需设置 PRESENT 位（Valid）
        clear_pgdir(pa2kva(get_pa(pagedir2[vpn2])));
    }

    PTE *pagedir1 = (PTE *)pa2kva(get_pa(pagedir2[vpn2]));
    if (!get_attribute(pagedir1[vpn1], _PAGE_PRESENT)) {
        // alloc a new L1 page directory
        set_pfn(&pagedir1[vpn1], kva2pa(allocPage(1)) >> NORMAL_PAGE_SHIFT);
        set_attribute(&pagedir1[vpn1], _PAGE_PRESENT); // 对非叶子页表项，只需设置 PRESENT 位（Valid）
        clear_pgdir(pa2kva(get_pa(pagedir1[vpn1])));
    }

    PTE *pagedir0 = (PTE *)pa2kva(get_pa(pagedir1[vpn1]));
    // if (!get_attribute(pagedir0[vpn0], _PAGE_PRESENT)) {
    // 分配一个实际的、存放数据的物理页框给 L0 页表项
    set_pfn(&pagedir0[vpn0], kva2pa(allocPage(1)) >> NORMAL_PAGE_SHIFT);
    set_attribute(&pagedir0[vpn0], _PAGE_PRESENT |                             // Valid
                                       _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC | // R/W/X
                                       _PAGE_USER |                            // User accessible
                                       _PAGE_ACCESSED | _PAGE_DIRTY);          // A/D
    clear_pgdir(pa2kva(get_pa(pagedir0[vpn0])));                               // 清零新分配的物理页
    // }

    print_va_at_pgdir(va, pcb->pgdir);
    local_flush_tlb_all();
    printl("[LEAVE alloc_page_helper]\n");

    return pa2kva(get_pa(pagedir0[vpn0])); // 返回该物理页对应的内核虚拟地址
}

uintptr_t shm_page_get(int key) {
    // TODO [P4-task4] shm_page_get:
    return 0;
}

void shm_page_dt(uintptr_t addr) {
    // TODO [P4-task4] shm_page_dt:
}
