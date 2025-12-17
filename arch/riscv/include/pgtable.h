#ifndef PGTABLE_H
#define PGTABLE_H

#include <assert.h>
#include <type.h>

#define SATP_MODE_SV39 8
#define SATP_MODE_SV48 9

#define SATP_ASID_SHIFT 44lu
#define SATP_MODE_SHIFT 60lu

#define NORMAL_PAGE_SHIFT 12lu
#define NORMAL_PAGE_SIZE (1lu << NORMAL_PAGE_SHIFT)
#define LARGE_PAGE_SHIFT 21lu
#define LARGE_PAGE_SIZE (1lu << LARGE_PAGE_SHIFT)

/*
 * Flush entire local TLB.  'sfence.vma' implicitly fences with the instruction
 * cache as well, so a 'fence.i' is not necessary.
 */
static inline void local_flush_tlb_all(void) {
    __asm__ __volatile__("sfence.vma" : : : "memory");
}

/* Flush one page from local TLB */
static inline void local_flush_tlb_page(unsigned long addr) {
    __asm__ __volatile__("sfence.vma %0" : : "r"(addr) : "memory");
}

static inline void local_flush_icache_all(void) {
    asm volatile("fence.i" ::: "memory");
}

static inline void set_satp(
    unsigned mode, unsigned asid, unsigned long ppn) {
    unsigned long __v =
        (unsigned long)(((unsigned long)mode << SATP_MODE_SHIFT) | ((unsigned long)asid << SATP_ASID_SHIFT) | ppn);
    __asm__ __volatile__("sfence.vma\ncsrw satp, %0" : : "rK"(__v) : "memory");
}

#define PGDIR_PA 0x51000000lu // use 51000000 page as PGDIR

/*
 * PTE format:
 * | XLEN-1  10 | 9             8 | 7 | 6 | 5 | 4 | 3 | 2 | 1 | 0
 *       PFN      reserved for SW   D   A   G   U   X   W   R   V
 */
//0x51002      0             0   0   0   0   0   0   0   0   1

#define _PAGE_ACCESSED_OFFSET 6

#define _PAGE_PRESENT (1 << 0)
#define _PAGE_READ (1 << 1)     /* Readable */
#define _PAGE_WRITE (1 << 2)    /* Writable */
#define _PAGE_EXEC (1 << 3)     /* Executable */
#define _PAGE_USER (1 << 4)     /* User */
#define _PAGE_GLOBAL (1 << 5)   /* Global */
#define _PAGE_ACCESSED (1 << 6) /* Set by hardware on any access */
#define _PAGE_DIRTY (1 << 7)    /* Set by hardware on any write */
#define _PAGE_SOFT (1 << 8)     /* Reserved for software */

#define _PAGE_PFN_SHIFT 10lu

#define VA_MASK ((1lu << 39) - 1)
#define VPN_MASK ((1lu << 9) - 1)
#define OFFSET_MASK ((1lu << 12) - 1)
#define KVA_MASK 0xffffffc000000000lu

#define PPN_BITS 9lu
#define NUM_PTE_ENTRY (1 << PPN_BITS)

// 页表项（格式定义见上方）:
// | 10(保留) | 26(PPN2) | 9(PPN1) | 9(PPN0) | 2(保留) | 8(控制) |
typedef uint64_t PTE;

/* 将 kernel virtual addr 翻译为 physical addr */
static inline uintptr_t kva2pa(uintptr_t kva) { // 通过平移实现
    /* TODO: [P4-task1] */
    // 由于是kernel virtual addr，以0xffff_ffc0_0000_0000开头
    return kva & (~KVA_MASK); // 去掉高位的虚拟地址部分
}

/* 将 physical addr 翻译为 kernel virtual addr */
static inline uintptr_t pa2kva(uintptr_t pa) {
    /* TODO: [P4-task1] */
    return pa | KVA_MASK; // 加上高位的虚拟地址部分
}

/* 从页表项 entry 中得到物理页地址 */
static inline uint64_t get_pa(PTE entry) {
    /* TODO: [P4-task1] */
    return (entry >> _PAGE_PFN_SHIFT) << NORMAL_PAGE_SHIFT;
}

/* 获取页表项 entry 的 PFN（page frame number） */
static inline long get_pfn(PTE entry) {
    /* TODO: [P4-task1] */
    return entry >> _PAGE_PFN_SHIFT;
}
/* 设置页表项 entry 的 PFN */
static inline void set_pfn(PTE *entry, uint64_t pfn) {
    /* TODO: [P4-task1] */
    *entry &= ((1lu << _PAGE_PFN_SHIFT) - 1); // 先清除原有的PFN部分，仍保有控制位
    *entry |= (pfn << _PAGE_PFN_SHIFT);       // 设置新的PFN部分
}

/* Get/Set attribute(s) of the `entry` */
static inline long get_attribute(PTE entry, uint64_t mask) {
    /* TODO: [P4-task1] */
    return entry & mask;
}
static inline void set_attribute(PTE *entry, uint64_t bits) {
    /* TODO: [P4-task1] */
    *entry &= ~(0xfflu); // 先清除原有的控制位部分
    *entry |= bits;      // 设置新的控制位部分
}

static inline void clear_pgdir(uintptr_t pgdir_addr) {
    /* TODO: [P4-task1] */
    for (int i = 0; i < NORMAL_PAGE_SIZE >> 3; i++) { // 按 8 字节清零，共计 512 个页表项
        ((long *)pgdir_addr)[i] = 0;
    }
}

/* Self Functions */

static inline uintptr_t va2kva(uintptr_t va, uintptr_t pgdir_va) {
    /* TODO: [P4-task1] */
    va &= VA_MASK;
    uint64_t vpn2 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS + PPN_BITS)) & VPN_MASK;
    uint64_t vpn1 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS)) & VPN_MASK;
    uint64_t vpn0 = (va >> NORMAL_PAGE_SHIFT) & VPN_MASK;

    PTE *pagedir2 = (PTE *)pgdir_va;
    if (!get_attribute(pagedir2[vpn2], _PAGE_PRESENT)) {
        // no such entry
        return 0;
    } else if (get_attribute(pagedir2[vpn2], _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC)) { // 是叶子页表项
        // pa found
        return pa2kva(get_pa(pagedir2[vpn2]) + (va & OFFSET_MASK));
    }

    PTE *pagedir1 = (PTE *)pa2kva(get_pa(pagedir2[vpn2]));
    if (!get_attribute(pagedir1[vpn1], _PAGE_PRESENT)) {
        // no such entry
        return 0;
    } else if (get_attribute(pagedir1[vpn1], _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC)) { // 是叶子页表项
        // pa found
        return pa2kva(get_pa(pagedir1[vpn1]) + (va & OFFSET_MASK));
    }

    PTE *pagedir0 = (PTE *)pa2kva(get_pa(pagedir1[vpn1]));
    if (!get_attribute(pagedir0[vpn0], _PAGE_PRESENT)) {
        // no such entry
        return 0;
    } else if (get_attribute(pagedir0[vpn0], _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC)) { // 是叶子页表项
        // pa found
        return pa2kva(get_pa(pagedir0[vpn0]) + (va & OFFSET_MASK));
    }

    assert(0); // four level pages, not supported
    return 0;
}

// 根据虚拟地址和页表基址，获取对应的页表项指针
static inline PTE *get_pte(uintptr_t va, uintptr_t pgdir_va) {
    va &= VA_MASK;
    uint64_t vpn2 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS + PPN_BITS)) & VPN_MASK;
    uint64_t vpn1 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS)) & VPN_MASK;
    uint64_t vpn0 = (va >> NORMAL_PAGE_SHIFT) & VPN_MASK;

    PTE *pgd = (PTE *)pgdir_va; // page global directory
    if (!get_attribute(pgd[vpn2], _PAGE_PRESENT)) {
        // no such entry
        return 0;
    } else if (get_attribute(pgd[vpn2], _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC)) {
        // pa found
        return &pgd[vpn2]; // 1GB large page
    }

    PTE *pmd = (PTE *)pa2kva(get_pa(pgd[vpn2])); // page middle directory
    if (!get_attribute(pmd[vpn1], _PAGE_PRESENT)) {
        // no such entry
        return 0;
    } else if (get_attribute(pmd[vpn1], _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC)) {
        // pa found
        return &pmd[vpn1]; // 2MB large page
    }

    PTE *pte = (PTE *)pa2kva(get_pa(pmd[vpn1])); // page table entry
    if (!get_attribute(pte[vpn0], _PAGE_PRESENT)) {
        // no such entry
        return 0;
    } else if (get_attribute(pte[vpn0], _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC)) {
        // pa found
        return &pte[vpn0]; // 4KB normal page
    }

    // four level pages
    assert(0);
    return 0;
}

static inline void clear_pte(uintptr_t va, uintptr_t pgdir_va) {
    va &= VA_MASK;
    uint64_t vpn2 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS + PPN_BITS)) & VPN_MASK;
    uint64_t vpn1 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS)) & VPN_MASK;
    uint64_t vpn0 = (va >> NORMAL_PAGE_SHIFT) & VPN_MASK;

    PTE *pgd = (PTE *)pgdir_va;
    assert(get_attribute(pgd[vpn2], _PAGE_PRESENT));
    assert(!get_attribute(pgd[vpn2], _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC));

    PTE *pmd = (PTE *)pa2kva(get_pa(pgd[vpn2]));
    assert(get_attribute(pmd[vpn1], _PAGE_PRESENT));
    assert(!get_attribute(pmd[vpn1], _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC));

    PTE *pte = (PTE *)pa2kva(get_pa(pmd[vpn1]));
    assert(get_attribute(pte[vpn0], _PAGE_PRESENT));
    assert(get_attribute(pte[vpn0], _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC));

    set_attribute(&pte[vpn0], 0);
    local_flush_tlb_all();
    return;
}

#endif // PGTABLE_H
