#include <os/ioremap.h>
#include <os/kernel.h>
#include <os/mm.h>
#include <os/task.h>
#include <os/time.h>

// NOTE: A/C-core
static ptr_t kernMemCurr = FREEMEM_KERNEL;
pgctrl_t ctrld_pg[MAX_FREE_PAGE]; // pages under control
spgctrl_t swps[MAX_SWAP_PAGE];    // swapped pages under control
list_head freepages_head;
list_head swaparea_head;

// random realization
static int x = 0;

void srand(uint32_t seed) {
    x = seed;
}

int rand(void) {
    uint64_t tmp = 0x5deece66dll * x + 0xbll;
    x = tmp & 0x7fffffff;
    return x;
}

ptr_t allocPage(int numPage) { // 从自由内存池中分配连续的 numPage 个 4K 页
    // align PAGE_SIZE
    ptr_t ret = ROUND(kernMemCurr, PAGE_SIZE);
    kernMemCurr = ret + numPage * PAGE_SIZE;
    return ret;
}

void init_pages_lists() {
    INIT_LIST_HEAD(&freepages_head);
    INIT_LIST_HEAD(&swaparea_head);
    // 初始化空闲页链表
    for (int i = 0; i < MAX_FREE_PAGE; i++) {
        ctrld_pg[i].kva = allocPage(1); // 分配一页物理内存，并映射到内核虚拟地址空间，基本视为常量
        ctrld_pg[i].va = 0;
        ctrld_pg[i].owner = -1;
        ctrld_pg[i].owner_pcb = NULL;
        list_add_tail(&ctrld_pg[i].list, &freepages_head); // 加入空闲链表
    }

    int imgsize = *(int *)(0x502001f0); // get image size from boot info, already aligned in createimg.c
    int cnt = imgsize / PAGE_SIZE;
    for (int i = 0; i < MAX_SWAP_PAGE; i++) {
        swps[i].blkid = cnt; // 基本视为常量
        cnt += PAGE_SIZE / SECTOR_SIZE;
        swps[i].va = 0;
        swps[i].owner = -1;
        list_add_tail(&swps[i].list, &swaparea_head); // 加入交换区链表
    }
}

ptr_t alloc2pcb(uintptr_t va, pcb_t *pcb) {
    va &= VA_MASK;
    va >>= NORMAL_PAGE_SHIFT;
    va <<= NORMAL_PAGE_SHIFT; // 对齐到页边界
    if (!pcb) {
        ptr_t ret = allocPage(1);
        return ret;
    }
    printl("[IN alloc]\n");
    if (list_empty(&freepages_head)) {
        swap_randomly();
    }
    list_node_t *node = list_pop(&freepages_head);
    pgctrl_t *newpage = list_entry(node, pgctrl_t, list);
    newpage->va = va;
    newpage->owner = pcb->pid;
    newpage->owner_pcb = pcb;
    list_add_tail(&newpage->list, &pcb->used_pageframes);
    pf_list_print(&pcb->used_pageframes);
    printl("[LEAVE alloc]\n\n");
    return newpage->kva; // 返回分配的连续页的起始内核虚拟地址
}

void free_pcb_pgs(pcb_t *pcb) {
    printl("[IN free_pcb_pgs] pid %d\n", pcb->pid);
    // 释放该pcb所拥有的物理页
    pgctrl_t *pg, *nxtpg;
    list_for_each_entry_safe(pg, nxtpg, &pcb->used_pageframes, list) { // 保证在遍历过程中可以安全地删除节点
        printl("Free page kva 0x%x va 0x%lx owner %d\n", pg->kva, pg->va, pg->owner);
        list_delete(&pg->list); // 从 pcb 的已用页链表中删除该页
        // 回收到空闲页链表中
        pg->va = 0;
        pg->owner = -1;
        pg->owner_pcb = NULL;
        list_add_tail(&pg->list, &freepages_head);
    }
    pf_list_print(&pcb->used_pageframes);
    printl("[LEAVE free_pcb_pgs]\n\n");
}

void swapout(int pgid) { // 换出的页一定有对应的页表项和PCB
    // TODO [P4-task3] swapout:
    printl("[in swap_out]\n");

    list_node_t *new_swp_node = list_pop(&swaparea_head);
    assert(new_swp_node);

    spgctrl_t *new_swp = list_entry(new_swp_node, spgctrl_t, list);
    assert(new_swp->blkid);

    new_swp->va = ctrld_pg[pgid].va;
    new_swp->owner = ctrld_pg[pgid].owner;
    list_add_tail(&new_swp->list, &ctrld_pg[pgid].owner_pcb->swapped_pageframes);

    bios_sd_write(kva2pa(ctrld_pg[pgid].kva), PAGE_SIZE / SECTOR_SIZE, new_swp->blkid);

    printl("[va 0x%lx owener %d] kva 0x%x is swapped into block_id %d\n",
           ctrld_pg[pgid].va, ctrld_pg[pgid].owner, ctrld_pg[pgid].kva, new_swp->blkid);

    clear_pte(ctrld_pg[pgid].va, ctrld_pg[pgid].owner_pcb->pgdir);

    // 回收到空闲页链表中
    ctrld_pg[pgid].va = 0;
    ctrld_pg[pgid].owner = -1;
    ctrld_pg[pgid].owner_pcb = NULL;
    list_delete(&ctrld_pg[pgid].list);
    list_add_tail(&ctrld_pg[pgid].list, &freepages_head);

    printl("[leave swap_out]\n");
}

void swap_randomly() { // 换出一定在满页时进行
    // TODO [P4-task3] swap_randomly:
    printl("[in swap_randomly]\n\n");
    srand(get_ticks());
    // 从链表中随机选择一个非页表项页进行换出
    int lucky_pf_id = x % MAX_FREE_PAGE;
    int found = 0;
    do {
        if (ctrld_pg[lucky_pf_id].va) { // 不为0表示该页不是页表项页
            found = 1;
            break;
        }
        lucky_pf_id++;
        lucky_pf_id %= MAX_FREE_PAGE;
    } while (lucky_pf_id != x % MAX_FREE_PAGE);
    if (!found) {
        printl("Error: no swappable page found in swap_randomly!\n");
        assert(0);
    }

    printl("Randomly choose page index %d to swap out\n", lucky_pf_id);

    swapout(lucky_pf_id);

    printl("[leave swap_randomly]\n\n");
}

void swapin(spgctrl_t *swp, pcb_t *pcb) {
    // TODO [P4-task3] swapin:
    printl("[in swap_in]\n\n");

    ptr_t new_pf_kva = alloc_page_helper(swp->va, pcb);

    bios_sd_read(kva2pa(new_pf_kva), PAGE_SIZE / SECTOR_SIZE, swp->blkid);

    printl("[va 0x%lx owener %d] block_id %d is swapped into kva 0x%x\n",
           swp->va, swp->owner, swp->blkid, new_pf_kva);

    swp->va = 0;
    swp->owner = -1;
    list_delete(&swp->list);
    list_add_tail(&swp->list, &swaparea_head);

    printl("[leave swap_in]\n\n");
}

spgctrl_t *pop_swap(ptr_t va, pcb_t *pcb) {
    // TODO [P4-task3] pop_swap:
    va &= VA_MASK;
    va >>= NORMAL_PAGE_SHIFT;
    va <<= NORMAL_PAGE_SHIFT; // 对齐到页边界
    spgctrl_t *swp;
    list_for_each_entry(swp, &pcb->swapped_pageframes, list) { // 不需要safe，因为删除后直接返回
        if (swp->va == va && swp->owner == pcb->pid) {
            list_delete(&swp->list);
            return swp;
        }
    }
    return NULL;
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

void print_va_at_pgdir(uintptr_t va, uintptr_t pgdir_va) {
    va &= VA_MASK;
    uint64_t vpn2 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS + PPN_BITS)) & VPN_MASK;
    uint64_t vpn1 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS)) & VPN_MASK;
    uint64_t vpn0 = (va >> NORMAL_PAGE_SHIFT) & VPN_MASK;

    printl("va    %lx\n", va);
    printl("pgdir %lx\n", pgdir_va);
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

/* this is used for mapping kernel virtual address into user page table */
void share_pgtable(uintptr_t dest_pgdir, uintptr_t src_pgdir) {
    // TODO [P4-task1] share_pgtable:
    uintptr_t kva = pa2kva(PGDIR_PA); // kva = 0xffff_ffc0_5xxx_xxxx
    kva &= VA_MASK;
    uint64_t vpn2 = kva >> (NORMAL_PAGE_SHIFT + PPN_BITS + PPN_BITS) & VPN_MASK;
    ((PTE *)dest_pgdir)[vpn2] = ((PTE *)src_pgdir)[vpn2];

    // for [p5-task1]
    // iova = 0xffff_ffe0_?xxx_xxxx // 1GB
    uintptr_t iova = IO_ADDR_START;
    iova &= VA_MASK;
    vpn2 = iova >> (NORMAL_PAGE_SHIFT + PPN_BITS + PPN_BITS) & VPN_MASK;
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
        set_pfn(&pagedir2[vpn2], kva2pa(alloc2pcb(0, pcb)) >> NORMAL_PAGE_SHIFT);
        set_attribute(&pagedir2[vpn2], _PAGE_PRESENT); // 对非叶子页表项，只需设置 PRESENT 位（Valid）
        clear_pgdir(pa2kva(get_pa(pagedir2[vpn2])));
    }

    PTE *pagedir1 = (PTE *)pa2kva(get_pa(pagedir2[vpn2]));
    if (!get_attribute(pagedir1[vpn1], _PAGE_PRESENT)) {
        // alloc a new L1 page directory
        set_pfn(&pagedir1[vpn1], kva2pa(alloc2pcb(0, pcb)) >> NORMAL_PAGE_SHIFT);
        set_attribute(&pagedir1[vpn1], _PAGE_PRESENT); // 对非叶子页表项，只需设置 PRESENT 位（Valid）
        clear_pgdir(pa2kva(get_pa(pagedir1[vpn1])));
    }

    PTE *pagedir0 = (PTE *)pa2kva(get_pa(pagedir1[vpn1]));
    // if (!get_attribute(pagedir0[vpn0], _PAGE_PRESENT)) {
    // 分配一个实际的、存放数据的物理页框给 L0 页表项
    set_pfn(&pagedir0[vpn0], kva2pa(alloc2pcb(va, pcb)) >> NORMAL_PAGE_SHIFT);
    set_attribute(&pagedir0[vpn0], _PAGE_PRESENT |                             // Valid
                                       _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC | // R/W/X
                                       _PAGE_USER |                            // User accessible
                                       _PAGE_ACCESSED | _PAGE_DIRTY);          // A/D
    clear_pgdir(pa2kva(get_pa(pagedir0[vpn0])));                               // 清零新分配的物理页
    // }

    print_va_at_pgdir(va, pcb->pgdir);
    local_flush_tlb_all();
    printl("[LEAVE alloc_page_helper]\n\n");

    return pa2kva(get_pa(pagedir0[vpn0])); // 返回该物理页对应的内核虚拟地址
}

uintptr_t shm_page_get(int key) {
    // TODO [P4-task4] shm_page_get:
    return 0;
}

void shm_page_dt(uintptr_t addr) {
    // TODO [P4-task4] shm_page_dt:
}

uintptr_t check_va2kva(uintptr_t va, pcb_t *owner_pcb) {
    uintptr_t kva = va2kva(va, owner_pcb->pgdir);
    if (!kva) {
        spgctrl_t *swp = pop_swap(va, owner_pcb);
        if (!swp) {
            return 0;
        }
        swapin(swp, owner_pcb);
        kva = va2kva(va, owner_pcb->pgdir);
    }
    assert(kva);
    return kva;
}

void map_device_page(uintptr_t va, uintptr_t pa, PTE *pgdir) {
    va &= VA_MASK;
    uint64_t vpn2 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS + PPN_BITS)) & VPN_MASK;
    uint64_t vpn1 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS)) & VPN_MASK;
    uint64_t vpn0 = (va >> NORMAL_PAGE_SHIFT) & VPN_MASK;

    PTE *pgd = (PTE *)pgdir;
    if (!get_attribute(pgd[vpn2], _PAGE_PRESENT)) {
        set_pfn(&pgd[vpn2], kva2pa(alloc2pcb(0, 0)) >> NORMAL_PAGE_SHIFT);
        set_attribute(&pgd[vpn2], _PAGE_PRESENT);
        clear_pgdir(pa2kva(get_pa(pgd[vpn2])));
    }

    PTE *pmd = (PTE *)pa2kva(get_pa(pgd[vpn2]));
    if (!get_attribute(pmd[vpn1], _PAGE_PRESENT)) {
        set_pfn(&pmd[vpn1], kva2pa(alloc2pcb(0, 0)) >> NORMAL_PAGE_SHIFT);
        set_attribute(&pmd[vpn1], _PAGE_PRESENT);
        clear_pgdir(pa2kva(get_pa(pmd[vpn1])));
    }

    PTE *pte = (PTE *)pa2kva(get_pa(pmd[vpn1]));
    assert(!get_attribute(pte[vpn0], _PAGE_PRESENT));
    set_pfn(&pte[vpn0], pa >> NORMAL_PAGE_SHIFT);
    set_attribute(&pte[vpn0], _PAGE_PRESENT | _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC |
                                  _PAGE_USER | _PAGE_ACCESSED | _PAGE_DIRTY);

    local_flush_tlb_all();
}
