#include <os/fs.h>
#include <os/kernel.h>
#include <os/mm.h>
#include <os/sched.h>
#include <os/string.h>
#include <os/task.h>

#define CAL_SB_MEMBER 0

static fdesc_t fdesc_array[NUM_FDESCS];
static uint8_t sd_buffer[SECTOR_SIZE];
static superblock_t sb;

static uint32_t lookup_entry(uint32_t dir_ino, const char *name);

static void sync_inode(uint32_t ino, inode_t *inode) {
    uint8_t buf[SECTOR_SIZE];
    bios_sd_read(kva2pa((uintptr_t)buf), 1, sb.inode_tb_lba + (ino / INODE_PER_SEC));
    memcpy(buf + (ino % INODE_PER_SEC) * sizeof(inode_t), (uint8_t *)inode, sizeof(inode_t));
    bios_sd_write(kva2pa((uintptr_t)buf), 1, sb.inode_tb_lba + (ino / INODE_PER_SEC));
}

static void ino2inode(uint32_t ino, inode_t *inode) {
    // TODO [P6-task1]: Implement ino2inode
    uint8_t buf[SECTOR_SIZE];
    bios_sd_read(kva2pa((uintptr_t)buf), 1, sb.inode_tb_lba + (ino / INODE_PER_SEC));
    memcpy((uint8_t *)inode, buf + (ino % INODE_PER_SEC) * sizeof(inode_t), sizeof(inode_t));
}

static uint32_t alloc_ino(void) {
    // TODO [P6-task1]: Implement alloc_ino
    uint32_t ret_ino = 0;
    uint8_t buf[SECTOR_SIZE];
    for (int i = 0; i < sb.inode_bm_sects; i++) {
        bios_sd_read(kva2pa((uintptr_t)buf), 1, sb.inode_bm_lba + i);
        for (int j = 0; j < SECTOR_SIZE; j++) {
            if (buf[j] != 0xFF) { // 还有空闲 inode
                uint8_t tmp = buf[j];
                while (tmp & 1) {
                    tmp >>= 1;
                    ret_ino++;
                }
                buf[j] |= 1 << (ret_ino % 8);
                bios_sd_write(kva2pa((uintptr_t)buf), 1, sb.inode_bm_lba + i);
                return ret_ino;
            }
            ret_ino += 8;
        }
    }
    return 0; // 0 usually reserved for root, or means failure if handled
}

static void free_ino(uint32_t ino) {
    // TODO [P6-task1]: Implement free_ino
    uint8_t buf[SECTOR_SIZE];
    bios_sd_read(kva2pa((uintptr_t)buf), 1, sb.inode_bm_lba + ino / (SECTOR_SIZE * 8));
    buf[(ino % (SECTOR_SIZE * 8)) / 8] &= ~(1 << (ino % 8));
    bios_sd_write(kva2pa((uintptr_t)buf), 1, sb.inode_bm_lba + ino / (SECTOR_SIZE * 8));
}

static uint32_t alloc_block(void) {
    // TODO [P6-task1]: Implement alloc_block
    uint32_t ret_blk = 0;
    uint8_t buf[SECTOR_SIZE];
    for (int i = 0; i < sb.block_bm_sects; i++) {
        bios_sd_read(kva2pa((uintptr_t)buf), 1, sb.block_bm_lba + i);
        for (int j = 0; j < SECTOR_SIZE; j++) {
            if (buf[j] != 0xFF) { // 还有空闲数据块
                uint8_t tmp = buf[j];
                while (tmp & 1) {
                    tmp >>= 1;
                    ret_blk++;
                }
                buf[j] |= 1 << (ret_blk % 8);
                bios_sd_write(kva2pa((uintptr_t)buf), 1, sb.block_bm_lba + i);
                return ret_blk;
            }
            ret_blk += 8;
        }
    }
    return ret_blk;
}

static void free_block(uint32_t blk) { // 只改标记，不清零数据块内容
    // TODO [P6-task1]: Implement free_block
    uint8_t buf[SECTOR_SIZE];
    bios_sd_read(kva2pa((uintptr_t)buf), 1, sb.block_bm_lba + blk / (SECTOR_SIZE * 8));
    buf[(blk % (SECTOR_SIZE * 8)) / 8] &= ~(1 << (blk % 8));
    bios_sd_write(kva2pa((uintptr_t)buf), 1, sb.block_bm_lba + blk / (SECTOR_SIZE * 8));
}


static void free_all_blocks(inode_t *inode) {
    int i, j, k;
    uint32_t buf[SECTOR_SIZE / sizeof(uint32_t)]; // Small stack buffer (512B)

    // Helper macro to convert LBA (Sector Address) to Block Index
    #define LBA2BLK(lba) (((lba) - sb.data_start_lba) / SEC_PER_BLK)

    // 1. Free direct blocks
    for (i = 0; i < FS_DIRECT_NUM; i++) {
        if (inode->isectors[i]) {
            free_block(LBA2BLK(inode->isectors[i]));
            inode->isectors[i] = 0;
        }
    }

    // 2. Free L1 indirect blocks
    if (inode->isize > FS_DIRECT_NUM * BLOCK_SIZE && inode->L1indirect) {
        // Iterate over sectors of the L1 index block
        for (i = 0; i < SEC_PER_BLK; i++) {
            bios_sd_read(kva2pa((uintptr_t)buf), 1, inode->L1indirect + i);
            for (j = 0; j < SECTOR_SIZE / sizeof(uint32_t); j++) {
                if (buf[j])
                    free_block(LBA2BLK(buf[j]));
            }
        }
        free_block(LBA2BLK(inode->L1indirect)); // Free the index block itself
        inode->L1indirect = 0;
    }

    // 3. Free L2 indirect blocks
    if (inode->isize > (FS_DIRECT_NUM + BLOCK_SIZE / sizeof(uint32_t)) * BLOCK_SIZE && inode->L2indirect) {
        // Iterate over sectors of the L2 index block
        for (i = 0; i < SEC_PER_BLK; i++) {
            bios_sd_read(kva2pa((uintptr_t)buf), 1, inode->L2indirect + i);
            for (j = 0; j < SECTOR_SIZE / sizeof(uint32_t); j++) {
                uint32_t l1_idx = buf[j];
                if (l1_idx) {
                    // Need a separate buffer to avoid overwriting 'buf' which holds L2 pointers
                    uint32_t l1_buf[SECTOR_SIZE / sizeof(uint32_t)];
                    for (k = 0; k < SEC_PER_BLK; k++) {
                        bios_sd_read(kva2pa((uintptr_t)l1_buf), 1, l1_idx + k);
                        for (int m = 0; m < SECTOR_SIZE / sizeof(uint32_t); m++) {
                            if (l1_buf[m])
                                free_block(LBA2BLK(l1_buf[m]));
                        }
                    }
                    free_block(LBA2BLK(l1_idx)); // Free the L1 index block
                }
            }
        }
        free_block(LBA2BLK(inode->L2indirect)); // Free the L2 index block
        inode->L2indirect = 0;
    }
}

static uint32_t lookup_in_sector(uint32_t sector, const char *name) {
    uint8_t buf[SECTOR_SIZE];
    bios_sd_read(kva2pa((uintptr_t)buf), 1, sector);
    dentry_t *dentry = (dentry_t *)buf;
    for (int j = 0; j < SECTOR_SIZE / sizeof(dentry_t); j++) {
        if (dentry[j].ino == 0 && dentry[j].filename[0] == '\0')
            continue;
        if (strcmp(dentry[j].filename, name) == 0)
            return dentry[j].ino;
    }
    return 0xFFFFFFFF;
}

// Helper: Get the inode number of a file in a directory
static uint32_t lookup_entry(uint32_t dir_ino, const char *name) {
    inode_t dir;
    ino2inode(dir_ino, &dir);
    // iterate blocks
    uint32_t i, j, k;
    uint32_t block_id;

    // 1. Direct pointers
    for (i = 0; i < FS_DIRECT_NUM; i++) {
        block_id = dir.isectors[i];
        if (block_id == 0)
            continue;

        // Fix: scan all sectors in the block
        for (k = 0; k < SEC_PER_BLK; k++) {
            uint32_t ret = lookup_in_sector(block_id + k, name);
            if (ret != 0xFFFFFFFF)
                return ret;
        }
    }

    // 2. L1 Indirect
    // Use smaller buffer on stack to avoid stack overflow (512B vs 4KB)
    uint32_t indirect_buf[SECTOR_SIZE / sizeof(uint32_t)];

    if (dir.L1indirect && dir.isize > FS_DIRECT_NUM * BLOCK_SIZE) {
        for (i = 0; i < SEC_PER_BLK; i++) {
            bios_sd_read(kva2pa((uintptr_t)indirect_buf), 1, dir.L1indirect + i);
            for (j = 0; j < SECTOR_SIZE / sizeof(uint32_t); j++) {
                block_id = indirect_buf[j];
                if (block_id == 0)
                    continue;

                // Scan list data block
                for (k = 0; k < SEC_PER_BLK; k++) {
                    uint32_t ret = lookup_in_sector(block_id + k, name);
                    if (ret != 0xFFFFFFFF)
                        return ret;
                }
            }
        }
    }

    // 3. L2 Indirect
    if (dir.L2indirect && dir.isize > (FS_DIRECT_NUM + BLOCK_SIZE / sizeof(uint32_t)) * BLOCK_SIZE) {
        // Iterate L2 index block
        for (i = 0; i < SEC_PER_BLK; i++) {
            // Read one sector of L2 index
            bios_sd_read(kva2pa((uintptr_t)indirect_buf), 1, dir.L2indirect + i);
            for (j = 0; j < SECTOR_SIZE / sizeof(uint32_t); j++) {
                uint32_t l1_idx_lba = indirect_buf[j];
                if (l1_idx_lba == 0)
                    continue;

                // Save current L2 sector data because reuse of indirect_buf
                // Actually safer to assume we can't easily recurse efficiently without more stack.
                // But since we process linearly, we can just read L1 index sector by sector.
                // WE MUST BE CAREFUL: accessing l1_idx_lba requires reading ANOTHER sector into a buffer.
                // Solution: We need a second small buffer or be careful.
                // Since this is single threaded and simple, let's use another small stack buffer.

                uint32_t l1_idx_buf[SECTOR_SIZE / sizeof(uint32_t)];
                for (k = 0; k < SEC_PER_BLK; k++) {
                    bios_sd_read(kva2pa((uintptr_t)l1_idx_buf), 1, l1_idx_lba + k);
                    for (int m = 0; m < SECTOR_SIZE / sizeof(uint32_t); m++) {
                        block_id = l1_idx_buf[m];
                        if (block_id == 0)
                            continue;

                        // Scan data block
                        for (int n = 0; n < SEC_PER_BLK; n++) {
                            uint32_t ret = lookup_in_sector(block_id + n, name);
                            if (ret != 0xFFFFFFFF)
                                return ret;
                        }
                    }
                }
            }
        }
    }
    return 0xFFFFFFFF; // Not found
}

static void add_dentry(uint32_t parent_ino, uint32_t ino, const char *filename) {
    inode_t parent;
    ino2inode(parent_ino, &parent);

    uint32_t i, j, k;
    uint32_t block_id;
    uint32_t indirect_buf[SECTOR_SIZE / sizeof(uint32_t)];

    // --- Phase 1: Try to find a free slot in existing blocks ---

    // 1. Direct pointers scan
    for (i = 0; i < FS_DIRECT_NUM; i++) {
        if (parent.isectors[i] == 0)
            continue;
        block_id = parent.isectors[i];
        for (k = 0; k < SEC_PER_BLK; k++) {
            bios_sd_read(kva2pa((uintptr_t)sd_buffer), 1, block_id + k);
            dentry_t *dentry = (dentry_t *)sd_buffer;
            for (j = 0; j < SECTOR_SIZE / sizeof(dentry_t); j++) {
                if (dentry[j].ino == 0 && dentry[j].filename[0] == '\0') { // reuse slot
                    dentry[j].ino = ino;
                    strcpy(dentry[j].filename, filename);
                    bios_sd_write(kva2pa((uintptr_t)sd_buffer), 1, block_id + k);
                    return;
                }
            }
        }
    }

    // 2. L1 Indirect scan
    if (parent.L1indirect) {
        for (i = 0; i < SEC_PER_BLK; i++) {
            bios_sd_read(kva2pa((uintptr_t)indirect_buf), 1, parent.L1indirect + i);
            for (j = 0; j < SECTOR_SIZE / sizeof(uint32_t); j++) {
                block_id = indirect_buf[j];
                if (block_id == 0)
                    continue;
                for (k = 0; k < SEC_PER_BLK; k++) {
                    bios_sd_read(kva2pa((uintptr_t)sd_buffer), 1, block_id + k);
                    dentry_t *dentry = (dentry_t *)sd_buffer;
                    for (int m = 0; m < SECTOR_SIZE / sizeof(dentry_t); m++) {
                        if (dentry[m].ino == 0 && dentry[m].filename[0] == '\0') {
                            dentry[m].ino = ino;
                            strcpy(dentry[m].filename, filename);
                            bios_sd_write(kva2pa((uintptr_t)sd_buffer), 1, block_id + k);
                            return;
                        }
                    }
                }
            }
        }
    }

    // --- Phase 2: Allocate a new block and append ---
    uint32_t new_blk = alloc_block();
    uint32_t new_lba = new_blk * SEC_PER_BLK + sb.data_start_lba;

    // Initialize new block
    bzero(sd_buffer, SECTOR_SIZE);
    dentry_t *dentry = (dentry_t *)sd_buffer;
    dentry[0].ino    = ino;
    strcpy(dentry[0].filename, filename);
    bios_sd_write(kva2pa((uintptr_t)sd_buffer), 1, new_lba);
    // Clear remaining sectors
    bzero(sd_buffer, SECTOR_SIZE);
    for (k = 1; k < SEC_PER_BLK; k++)
        bios_sd_write(kva2pa((uintptr_t)sd_buffer), 1, new_lba + k);

    // Link: Direct
    for (i = 0; i < FS_DIRECT_NUM; i++) {
        if (parent.isectors[i] == 0) {
            parent.isectors[i] = new_lba;
            uint32_t limit     = (i + 1) * BLOCK_SIZE;
            if (parent.isize < limit)
                parent.isize = limit;
            sync_inode(parent_ino, &parent);
            return;
        }
    }

    // Link: L1
    if (parent.L1indirect == 0) {
        uint32_t blk      = alloc_block();
        parent.L1indirect = blk * SEC_PER_BLK + sb.data_start_lba;
        bzero(sd_buffer, SECTOR_SIZE);
        for (k = 0; k < SEC_PER_BLK; k++)
            bios_sd_write(kva2pa((uintptr_t)sd_buffer), 1, parent.L1indirect + k);
        // Do not return here, fall through to link
    }
    for (i = 0; i < SEC_PER_BLK; i++) {
        bios_sd_read(kva2pa((uintptr_t)indirect_buf), 1, parent.L1indirect + i);
        for (j = 0; j < SECTOR_SIZE / sizeof(uint32_t); j++) {
            if (indirect_buf[j] == 0) {
                indirect_buf[j] = new_lba;
                bios_sd_write(kva2pa((uintptr_t)indirect_buf), 1, parent.L1indirect + i);

                uint32_t entry_idx   = i * (SECTOR_SIZE / 4) + j;
                uint32_t logical_blk = FS_DIRECT_NUM + entry_idx;
                uint32_t limit       = (logical_blk + 1) * BLOCK_SIZE;
                if (parent.isize < limit)
                    parent.isize = limit;
                sync_inode(parent_ino, &parent);
                return;
            }
        }
    }

    // Link: L2
    if (parent.L2indirect == 0) {
        uint32_t blk      = alloc_block();
        parent.L2indirect = blk * SEC_PER_BLK + sb.data_start_lba;
        bzero(sd_buffer, SECTOR_SIZE);
        for (k = 0; k < SEC_PER_BLK; k++)
            bios_sd_write(kva2pa((uintptr_t)sd_buffer), 1, parent.L2indirect + k);
        // Do not return, fall through
    }

    uint32_t l1_buf[SECTOR_SIZE / sizeof(uint32_t)];
    for (i = 0; i < SEC_PER_BLK; i++) {
        bios_sd_read(kva2pa((uintptr_t)indirect_buf), 1, parent.L2indirect + i);
        for (j = 0; j < SECTOR_SIZE / sizeof(uint32_t); j++) {
            uint32_t l1_addr      = indirect_buf[j];
            uint32_t l1_table_idx = i * (SECTOR_SIZE / 4) + j;

            if (l1_addr != 0) {
                // Check this L1 table for space
                for (int si = 0; si < SEC_PER_BLK; si++) {
                    bios_sd_read(kva2pa((uintptr_t)l1_buf), 1, l1_addr + si);
                    for (int sj = 0; sj < SECTOR_SIZE / sizeof(uint32_t); sj++) {
                        if (l1_buf[sj] == 0) {
                            l1_buf[sj] = new_lba;
                            bios_sd_write(kva2pa((uintptr_t)l1_buf), 1, l1_addr + si);

                            uint32_t offset_in_l1 = si * (SECTOR_SIZE / 4) + sj;
                            uint32_t logical_blk  = FS_DIRECT_NUM + 1024 + l1_table_idx * 1024 + offset_in_l1;
                            uint32_t limit        = (logical_blk + 1) * BLOCK_SIZE;
                            if (parent.isize < limit)
                                parent.isize = limit;
                            sync_inode(parent_ino, &parent);
                            return;
                        }
                    }
                }
            } else {
                // Allocate new L1 table
                uint32_t blk         = alloc_block();
                uint32_t new_l1_addr = blk * SEC_PER_BLK + sb.data_start_lba;

                bzero(l1_buf, SECTOR_SIZE);
                l1_buf[0] = new_lba;
                bios_sd_write(kva2pa((uintptr_t)l1_buf), 1, new_l1_addr);

                bzero(l1_buf, SECTOR_SIZE);
                for (k = 1; k < SEC_PER_BLK; k++)
                    bios_sd_write(kva2pa((uintptr_t)l1_buf), 1, new_l1_addr + k);

                indirect_buf[j] = new_l1_addr;
                bios_sd_write(kva2pa((uintptr_t)indirect_buf), 1, parent.L2indirect + i);

                uint32_t logical_blk = FS_DIRECT_NUM + 1024 + l1_table_idx * 1024 + 0;
                uint32_t limit       = (logical_blk + 1) * BLOCK_SIZE;
                if (parent.isize < limit)
                    parent.isize = limit;
                sync_inode(parent_ino, &parent);
                return;
            }
        }
    }
}

// Return inode number of the path. 0xFFFFFFFF on failure.
static uint32_t get_inode_of_path(char *path) {
    uint32_t curr = current_running->cwd_ino;
    char *p       = path;
    if (*p == '/') {
        curr = 0;
        p++;
    }

    char component[MAX_FILE_NAME_LEN];
    while (*p) {
        int len     = 0;
        char *start = p;
        while (*p && *p != '/') {
            p++;
            len++;
        }

        while (*p == '/')
            p++;

        if (len > 0) {
            if (len >= MAX_FILE_NAME_LEN)
                return 0xFFFFFFFF;
            memcpy((uint8_t *)component, (uint8_t *)start, len);
            component[len] = '\0';

            if (strcmp(component, ".") == 0) {
                continue;
            } else if (strcmp(component, "..") == 0) {
                uint32_t next = lookup_entry(curr, "..");
                if (next == 0xFFFFFFFF)
                    return 0xFFFFFFFF;
                curr = next;
            } else {
                uint32_t next = lookup_entry(curr, component);
                if (next == 0xFFFFFFFF)
                    return 0xFFFFFFFF;
                curr = next;
            }
        }
    }
    return curr;
}

// Helper for mkdir/touch: resolve parent directory and leaf name
// Returns 0 on success (parent found), -1 on error
static int get_parent_dir(char *path, uint32_t *parent_ino, char *name) {
    uint32_t curr = current_running->cwd_ino;
    char *p       = path;
    if (*p == '/') {
        curr = 0;
        p++;
    }

    char component[MAX_FILE_NAME_LEN];
    while (*p) {
        int len     = 0;
        char *start = p;
        while (*p && *p != '/') {
            p++;
            len++;
        }

        while (*p == '/')
            p++;

        if (len > 0) {
            if (len >= MAX_FILE_NAME_LEN)
                return -1;
            memcpy((uint8_t *)component, (uint8_t *)start, len);
            component[len] = '\0';

            if (*p == '\0') {
                // Last component
                strcpy(name, component);
                *parent_ino = curr;
                return 0;
            }

            uint32_t next = lookup_entry(curr, component);
            if (next == 0xFFFFFFFF)
                return -1;
            curr = next;
        }
    }
    return -1;
}

/************************************************************/

static void init_sb_info(void) {
#if CAL_SB_MEMBER
    uint32_t inode_bitmap_sects = MAX_FILE_NUM / (SECTOR_SIZE * 8);             // 每一位表示一个 inode 是否被占用，8 为一个字节有8位
    uint32_t inode_table_sects  = MAX_FILE_NUM * sizeof(inode_t) / SECTOR_SIZE; // 我们认为对齐由设计方保证
    uint32_t used_sects         = 1 + inode_bitmap_sects + inode_table_sects;   // 1 sector for superblock
    uint32_t free_sects         = FS_TOTAL_SECS - used_sects;
    uint32_t block_bitmap_sects = free_sects / (SECTOR_SIZE * 8) + (free_sects % (SECTOR_SIZE * 8) != 0);
#else
    uint32_t inode_bitmap_sects = 1;
    uint32_t inode_table_sects  = 512;
    uint32_t block_bitmap_sects = 32; // 能覆盖 131072 个数据块，即 1048576 个扇区
    uint32_t aligned_sects      = 6;  // 预留 6 个扇区给 data 区域对齐
    // uint32_t used_sects         = 552;     // 1 + 1 + 512 + 32 + 6
    // uint32_t free_sects         = 1048024; // FS_TOTAL_SECS - used_sects，外加 4KB/8扇区 对齐
    // uint32_t free_block_num     = 131003;  // 每个数据块 8 个扇区
#endif
    sb.magic          = SUPERBLOCK_MAGIC;
    sb.fs_lba_base    = FS_START_SEC;
    sb.fs_sec_const   = FS_TOTAL_SECS;
    sb.inode_const    = MAX_FILE_NUM;
    sb.block_bm_lba   = sb.fs_lba_base + 1; // 起始为 513
    sb.block_bm_sects = block_bitmap_sects;
    sb.inode_bm_lba   = sb.fs_lba_base + 1 + sb.block_bm_sects; // 起始为 545
    sb.inode_bm_sects = inode_bitmap_sects;
    sb.inode_tb_lba   = sb.fs_lba_base + 1 + sb.block_bm_sects + sb.inode_bm_sects; // 起始为 546
    sb.inode_tb_sects = inode_table_sects;
    sb.data_start_lba = sb.fs_lba_base + 1 + sb.block_bm_sects + sb.inode_bm_sects + sb.inode_tb_sects + aligned_sects; // 起始为 1064，预留 6 个扇区给 data 区域对齐
}

void check_fs(void) {
    init_sb_info();
    bios_sd_read(kva2pa((uintptr_t)sd_buffer), 1, sb.fs_lba_base);
    uint32_t origin_magic = *((uint32_t *)sd_buffer);
    if (origin_magic == SUPERBLOCK_MAGIC) {
        printk("> [FS] Found existing file system. Loading superblock...\n");
        memcpy((uint8_t *)&sb, sd_buffer, sizeof(superblock_t));
    } else {
        printk("> [FS] File system not found. Auto-initializing...\n");
        do_mkfs();
    }
}

int do_mkfs(void) { // 默认就是格式化整个虚拟磁盘
    // TODO [P6-task1]: Implement do_mkfs
    init_sb_info();

    // Re-calculate local vars for printing (optional, or move printing logic too)
    // Since we need them for loops below, we must re-calculate or make them global.
    // Simpler: Just re-calculate them here to keep scope clean.
#if CAL_SB_MEMBER
    uint32_t inode_bitmap_sects = MAX_FILE_NUM / (SECTOR_SIZE * 8);
    uint32_t inode_table_sects  = MAX_FILE_NUM * sizeof(inode_t) / SECTOR_SIZE;
    uint32_t used_sects         = 1 + inode_bitmap_sects + inode_table_sects;
    uint32_t free_sects         = FS_TOTAL_SECS - used_sects;
    uint32_t block_bitmap_sects = free_sects / (SECTOR_SIZE * 8) + (free_sects % (SECTOR_SIZE * 8) != 0);
#else
    uint32_t inode_table_sects  = 512;
    uint32_t block_bitmap_sects = 32;
#endif

    printk("> [MKFS] Start initializing File System...\n");
    // write superblock
    printk("> [MKFS] Writing superblock...\n");
    bios_sd_write(kva2pa((uintptr_t)&sb), 1, sb.fs_lba_base);
    printk("         Magic: 0x%X\n", sb.magic);
    printk("         Start Sector: %d, Total Sectors: %d\n", sb.fs_lba_base, sb.fs_sec_const);
    printk("         Max Inode Number: %d\n", sb.inode_const);
    printk("         Inode Map Offset: %d(%d), %d sectors\n", sb.inode_bm_lba - sb.fs_lba_base, sb.inode_bm_lba, sb.inode_bm_sects);
    printk("         Block Map Offset: %d(%d), %d sectors\n", sb.block_bm_lba - sb.fs_lba_base, sb.block_bm_lba, sb.block_bm_sects);
    printk("         Inode Table Offset: %d(%d), %d sectors\n", sb.inode_tb_lba - sb.fs_lba_base, sb.inode_tb_lba, sb.inode_tb_sects);
    printk("         Data Offset: %d(%d)\n", sb.data_start_lba - sb.fs_lba_base, sb.data_start_lba);
    printk("         Inode Entry Size: %dB, Dir Entry Size: %dB\n", sizeof(inode_t), sizeof(dentry_t));
    // write block bitmap
    printk("> [MKFS] Writing block bitmap...\n");
    bzero(sd_buffer, SECTOR_SIZE);
    sd_buffer[0] = 0x01; // data block 0 is used for root directory
    bios_sd_write(kva2pa((uintptr_t)sd_buffer), 1, sb.block_bm_lba);
    sd_buffer[0] = 0x00; // reset for further use
    for (int i = 1; i < block_bitmap_sects; i++) {
        bios_sd_write(kva2pa((uintptr_t)sd_buffer), 1, sb.block_bm_lba + i);
    }
    // write inode bitmap
    printk("> [MKFS] Writing inode bitmap...\n");
    sd_buffer[0] |= 0x01; // inode 0 is used for root directory
    bios_sd_write(kva2pa((uintptr_t)sd_buffer), 1, sb.inode_bm_lba);
    // write inode table
    printk("> [MKFS] Writing inode table...\n");
    sd_buffer[0] = 0x00; // reset for further use
    for (int i = 0; i < inode_table_sects; i++) {
        bios_sd_write(kva2pa((uintptr_t)sd_buffer), 1, sb.inode_tb_lba + i);
    }
    inode_t *root_inode     = (inode_t *)sd_buffer;
    root_inode->ino         = 0;
    root_inode->itype       = FD_DIRECTORY;
    root_inode->isize       = sizeof(dentry_t) << 1; // initially has two dentry: . and ..
    root_inode->ilink       = 2;                     // link count, initially 2
    root_inode->isectors[0] = sb.data_start_lba;     // data block 0
    bios_sd_write(kva2pa((uintptr_t)sd_buffer), 1, sb.inode_tb_lba);
    // write root directory data block
    printk("> [MKFS] Writing root directory data block...\n");
    bzero(sd_buffer, SECTOR_SIZE);
    dentry_t *dentry_ptr = (dentry_t *)sd_buffer;
    dentry_ptr->ino      = 0; // create '.' entry
    strcpy(dentry_ptr->filename, ".");
    dentry_ptr++;
    dentry_ptr->ino = 0; // create '..' entry
    strcpy(dentry_ptr->filename, "..");
    bios_sd_write(kva2pa((uintptr_t)sd_buffer), 1, sb.data_start_lba);
    printk("> [MKFS] File System initialization completed!\n");
    return 0; // do_mkfs succeeds
}

int do_statfs(void) {
    // TODO [P6-task1]: Implement do_statfs
    // 1. 读取超级块
    bios_sd_read(kva2pa((uintptr_t)sd_buffer), 1, FS_START_SEC);
    memcpy((uint8_t *)&sb, sd_buffer, SECTOR_SIZE);
    if (sb.magic != SUPERBLOCK_MAGIC) {
        printk("[ERROR] File System not initialized!\n");
        return -1; // file system not initialized
    }

    // 2. 统计 Inode 使用情况
    uint32_t used_inodes = 0;
    for (int i = 0; i < sb.inode_bm_sects; i++) {
        bios_sd_read(kva2pa((uintptr_t)sd_buffer), 1, sb.inode_bm_lba + i);
        for (int j = 0; j < SECTOR_SIZE; j++) {
            // 统计每个字节中 1 的个数
            uint8_t byte = sd_buffer[j];
            for (int bit = 0; bit < 8; bit++) {
                used_inodes += (byte >> bit) & 1;
            }
        }
    }

    // 3. 统计数据块使用情况
    uint32_t used_blocks = 0;
    for (int i = 0; i < sb.block_bm_sects; i++) {
        bios_sd_read(kva2pa((uintptr_t)sd_buffer), 1, sb.block_bm_lba + i);
        for (int j = 0; j < SECTOR_SIZE; j++) {
            uint8_t byte = sd_buffer[j];
            for (int bit = 0; bit < 8; bit++) {
                used_blocks += (byte >> bit) & 1;
            }
        }
    }

    // 计算总量（注意：这里的大小单位根据你的设计而定，通常 block 是 4KB/8扇区）
    uint32_t total_blocks = sb.block_bm_sects * SECTOR_SIZE * 8 - 69; // 减去预留的 69 个数据块: superblock(1), inode_bitmap(1), inode_table(512), block_bitmap(32), alignment(6)
    uint32_t total_inodes = sb.inode_bm_sects * SECTOR_SIZE * 8;
    uint32_t used_sects   = 552 + used_blocks * SEC_PER_BLK; // 已使用的扇区数

    // 4. 打印信息
    printk("Magic: 0x%X\n", sb.magic);
    printk("Used sector: %d/%d, Start sector: %d (0x%X)\n", used_sects, sb.fs_sec_const, sb.fs_lba_base, sb.fs_lba_base * SECTOR_SIZE);
    printk("Inode map offset: %d(%d), Used: %d/%d\n", sb.inode_bm_lba - sb.fs_lba_base, sb.inode_bm_sects, used_inodes, total_inodes);
    printk("Block map offset: %d(%d), Used: %d/%d\n", sb.block_bm_lba - sb.fs_lba_base, sb.block_bm_sects, used_blocks, total_blocks);
    printk("Inode table offset: %d(%d)\n", sb.inode_tb_lba - sb.fs_lba_base, sb.inode_tb_sects);
    printk("Data offset: %d(%d)\n", sb.data_start_lba - sb.fs_lba_base, sb.data_start_lba);
    printk("Inode entry size: %dB, Dir entry size: %dB\n", sizeof(inode_t), sizeof(dentry_t));

    return 0; // do_statfs succeeds
}

int do_cd(char *path) {
    // TODO [P6-task1]: Implement do_cd
    uint32_t ino = get_inode_of_path(path);
    if (ino == 0xFFFFFFFF)
        return -1;

    inode_t node;
    ino2inode(ino, &node);
    if (node.itype != FD_DIRECTORY)
        return -1;

    current_running->cwd_ino = ino;
    return 0; // do_cd succeeds
}

int do_mkdir(char *path) {
    // TODO [P6-task1]: Implement do_mkdir
    uint32_t parent_ino = 0; // Default to root
    char dirname[MAX_FILE_NAME_LEN];

    if (get_parent_dir(path, &parent_ino, dirname) != 0) {
        return -1;
    }

    if (lookup_entry(parent_ino, dirname) != 0xFFFFFFFF) {
        return -1; // Directory exists
    }

    uint32_t new_ino = alloc_ino();
    if (new_ino == 0 || new_ino >= MAX_FILE_NUM) {
        printl("now new_ino is %d\n", new_ino);
        printk("[ERROR] No free inode available!\n");
        return -1; // alloc_ino fails
    }
    uint32_t new_blk_lba = alloc_block() * SEC_PER_BLK + sb.data_start_lba;

    inode_t new_inode;
    bzero(&new_inode, sizeof(inode_t));
    new_inode.ino         = new_ino;
    new_inode.itype       = FD_DIRECTORY;
    new_inode.isize       = sizeof(dentry_t) << 1;
    new_inode.ilink       = 2; // . and ..
    new_inode.isectors[0] = new_blk_lba;

    sync_inode(new_ino, &new_inode);

    bzero(sd_buffer, SECTOR_SIZE);
    dentry_t *dentry_ptr = (dentry_t *)sd_buffer;
    dentry_ptr[0].ino    = new_ino; // '.'
    strcpy(dentry_ptr[0].filename, ".");
    dentry_ptr[1].ino = parent_ino; // '..'
    strcpy(dentry_ptr[1].filename, "..");
    bios_sd_write(kva2pa((uintptr_t)sd_buffer), 1, new_blk_lba);

    // Update parent link count ('..' in new dir points to parent)
    inode_t parent_inode;
    ino2inode(parent_ino, &parent_inode);
    parent_inode.ilink++;
    sync_inode(parent_ino, &parent_inode);

    add_dentry(parent_ino, new_ino, dirname);
    return 0; // do_mkdir succeeds
}

static int is_dir_empty(uint32_t dir_ino) {
    inode_t dir;
    ino2inode(dir_ino, &dir);

    uint32_t i, j, k;
    uint32_t block_id;
    uint32_t indirect_buf[SECTOR_SIZE / sizeof(uint32_t)];
    uint8_t sec_buf[SECTOR_SIZE];

    // 1. Direct pointers
    for (i = 0; i < FS_DIRECT_NUM; i++) {
        block_id = dir.isectors[i];
        if (block_id == 0)
            continue;
        for (k = 0; k < SEC_PER_BLK; k++) {
            bios_sd_read(kva2pa((uintptr_t)sec_buf), 1, block_id + k);
            dentry_t *dentry = (dentry_t *)sec_buf;
            for (j = 0; j < SECTOR_SIZE / sizeof(dentry_t); j++) {
                if (dentry[j].filename[0] != '\0') {
                    if (strcmp(dentry[j].filename, ".") != 0 && strcmp(dentry[j].filename, "..") != 0)
                        return 0; // Not empty
                }
            }
        }
    }

    // 2. L1 Indirect
    if (dir.L1indirect && dir.isize > FS_DIRECT_NUM * BLOCK_SIZE) {
        for (i = 0; i < SEC_PER_BLK; i++) {
            bios_sd_read(kva2pa((uintptr_t)indirect_buf), 1, dir.L1indirect + i);
            for (j = 0; j < SECTOR_SIZE / sizeof(uint32_t); j++) {
                block_id = indirect_buf[j];
                if (block_id == 0)
                    continue;
                for (k = 0; k < SEC_PER_BLK; k++) {
                    bios_sd_read(kva2pa((uintptr_t)sec_buf), 1, block_id + k);
                    dentry_t *dentry = (dentry_t *)sec_buf;
                    for (int m = 0; m < SECTOR_SIZE / sizeof(dentry_t); m++) {
                        if (dentry[m].filename[0] != '\0') {
                            if (strcmp(dentry[m].filename, ".") != 0 && strcmp(dentry[m].filename, "..") != 0)
                                return 0;
                        }
                    }
                }
            }
        }
    }

    // 3. L2 Indirect
    if (dir.L2indirect && dir.isize > (FS_DIRECT_NUM + BLOCK_SIZE / sizeof(uint32_t)) * BLOCK_SIZE) {
        for (i = 0; i < SEC_PER_BLK; i++) {
            bios_sd_read(kva2pa((uintptr_t)indirect_buf), 1, dir.L2indirect + i);
            for (j = 0; j < SECTOR_SIZE / sizeof(uint32_t); j++) {
                uint32_t l1_idx_lba = indirect_buf[j];
                if (l1_idx_lba == 0)
                    continue;

                uint32_t l1_idx_buf[SECTOR_SIZE / sizeof(uint32_t)];
                for (k = 0; k < SEC_PER_BLK; k++) {
                    bios_sd_read(kva2pa((uintptr_t)l1_idx_buf), 1, l1_idx_lba + k);
                    for (int m = 0; m < SECTOR_SIZE / sizeof(uint32_t); m++) {
                        block_id = l1_idx_buf[m];
                        if (block_id == 0)
                            continue;

                        for (int n = 0; n < SEC_PER_BLK; n++) {
                            bios_sd_read(kva2pa((uintptr_t)sec_buf), 1, block_id + n);
                            dentry_t *dentry = (dentry_t *)sec_buf;
                            for (int entry = 0; entry < SECTOR_SIZE / sizeof(dentry_t); entry++) {
                                if (dentry[entry].filename[0] != '\0') {
                                    if (strcmp(dentry[entry].filename, ".") != 0 && strcmp(dentry[entry].filename, "..") != 0)
                                        return 0; // Not empty
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    return 1;
}

static int remove_dentry(uint32_t parent_ino, const char *name) {
    inode_t parent;
    ino2inode(parent_ino, &parent);

    uint32_t i, j, k;
    uint32_t block_id;
    uint32_t indirect_buf[SECTOR_SIZE / sizeof(uint32_t)];
    uint8_t sec_buf[SECTOR_SIZE];

    // 1. Direct
    for (i = 0; i < FS_DIRECT_NUM; i++) {
        block_id = parent.isectors[i];
        if (block_id == 0)
            continue;
        for (k = 0; k < SEC_PER_BLK; k++) {
            bios_sd_read(kva2pa((uintptr_t)sec_buf), 1, block_id + k);
            dentry_t *dentry = (dentry_t *)sec_buf;
            for (j = 0; j < SECTOR_SIZE / sizeof(dentry_t); j++) {
                if (dentry[j].ino != 0 && strcmp(dentry[j].filename, name) == 0) {
                    dentry[j].ino         = 0;
                    dentry[j].filename[0] = '\0';
                    bios_sd_write(kva2pa((uintptr_t)sec_buf), 1, block_id + k);
                    return 0; // Removed
                }
            }
        }
    }

    // 2. L1 Indirect
    if (parent.L1indirect) {
        for (i = 0; i < SEC_PER_BLK; i++) {
            bios_sd_read(kva2pa((uintptr_t)indirect_buf), 1, parent.L1indirect + i);
            for (j = 0; j < SECTOR_SIZE / sizeof(uint32_t); j++) {
                block_id = indirect_buf[j];
                if (block_id == 0)
                    continue;
                for (k = 0; k < SEC_PER_BLK; k++) {
                    bios_sd_read(kva2pa((uintptr_t)sec_buf), 1, block_id + k);
                    dentry_t *dentry = (dentry_t *)sec_buf;
                    for (int m = 0; m < SECTOR_SIZE / sizeof(dentry_t); m++) {
                        if (dentry[m].ino != 0 && strcmp(dentry[m].filename, name) == 0) {
                            dentry[m].ino         = 0;
                            dentry[m].filename[0] = '\0';
                            bios_sd_write(kva2pa((uintptr_t)sec_buf), 1, block_id + k);
                            return 0;
                        }
                    }
                }
            }
        }
    }

    // 3. L2 Indirect
    if (parent.L2indirect) {
        for (i = 0; i < SEC_PER_BLK; i++) {
            bios_sd_read(kva2pa((uintptr_t)indirect_buf), 1, parent.L2indirect + i);
            for (j = 0; j < SECTOR_SIZE / sizeof(uint32_t); j++) {
                uint32_t l1_idx_lba = indirect_buf[j];
                if (l1_idx_lba == 0)
                    continue;

                uint32_t l1_idx_buf[SECTOR_SIZE / sizeof(uint32_t)];
                for (k = 0; k < SEC_PER_BLK; k++) {
                    bios_sd_read(kva2pa((uintptr_t)l1_idx_buf), 1, l1_idx_lba + k);
                    for (int m = 0; m < SECTOR_SIZE / sizeof(uint32_t); m++) {
                        block_id = l1_idx_buf[m];
                        if (block_id == 0)
                            continue;

                        for (int n = 0; n < SEC_PER_BLK; n++) {
                            bios_sd_read(kva2pa((uintptr_t)sec_buf), 1, block_id + n);
                            dentry_t *dentry = (dentry_t *)sec_buf;
                            for (int entry = 0; entry < SECTOR_SIZE / sizeof(dentry_t); entry++) {
                                if (dentry[entry].ino != 0 && strcmp(dentry[entry].filename, name) == 0) {
                                    dentry[entry].ino         = 0;
                                    dentry[entry].filename[0] = '\0';
                                    bios_sd_write(kva2pa((uintptr_t)sec_buf), 1, block_id + n);
                                    return 0; // Removed
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    return -1; // Not found
}

int do_rmdir(char *path) {
    uint32_t parent_ino = 0;
    char dirname[MAX_FILE_NAME_LEN];

    if (get_parent_dir(path, &parent_ino, dirname) != 0)
        return -1;

    uint32_t target_ino = lookup_entry(parent_ino, dirname);
    if (target_ino == 0xFFFFFFFF)
        return -1;

    inode_t target_inode;
    ino2inode(target_ino, &target_inode);

    if (target_inode.itype != FD_DIRECTORY)
        return -1; // Not a directory

    // Check if empty
    if (!is_dir_empty(target_ino)) {
        printk("[ERROR] Directory not empty\n");
        return -1;
    }

    // Free resources
    free_all_blocks(&target_inode);
    free_ino(target_ino);

    // Remove from parent
    remove_dentry(parent_ino, dirname);

    // Update parent link count (remove '..' pointing to parent)
    inode_t parent_inode;
    ino2inode(parent_ino, &parent_inode);
    parent_inode.ilink--;
    sync_inode(parent_ino, &parent_inode);

    return 0; // do_rmdir succeeds
}

static void ls_print_sector(uint32_t sector, int option) {
    uint8_t dir_buf[SECTOR_SIZE];
    bios_sd_read(kva2pa((uintptr_t)dir_buf), 1, sector);
    dentry_t *dentry = (dentry_t *)dir_buf;
    for (int j = 0; j < SECTOR_SIZE / sizeof(dentry_t); j++) {
        if (dentry[j].ino == 0 && dentry[j].filename[0] == '\0')
            continue;

        if (option == 1) {
            inode_t val;
            ino2inode(dentry[j].ino, &val);
            printk("%d %d %d %s\n", val.ino, val.ilink, val.isize, dentry[j].filename);
        } else {
            printk("%s ", dentry[j].filename);
        }
    }
}

int do_ls(char *path, int option) {
    uint32_t dir_ino = get_inode_of_path(path);
    if (dir_ino == 0xFFFFFFFF)
        return -1;

    inode_t dir;
    ino2inode(dir_ino, &dir);
    if (dir.itype != FD_DIRECTORY)
        return -1;

    uint32_t i, j, k;
    uint32_t block_id;
    uint32_t indirect_buf[SECTOR_SIZE / sizeof(uint32_t)];
    // uint8_t  dir_buf[SECTOR_SIZE]; // Removed, used in helper

    // 1. Direct pointers
    for (i = 0; i < FS_DIRECT_NUM; i++) {
        block_id = dir.isectors[i];
        if (block_id == 0)
            continue;
        for (k = 0; k < SEC_PER_BLK; k++) {
            ls_print_sector(block_id + k, option);
        }
    }

    // 2. L1 Indirect
    if (dir.L1indirect && dir.isize > FS_DIRECT_NUM * BLOCK_SIZE) {
        for (i = 0; i < SEC_PER_BLK; i++) {
            bios_sd_read(kva2pa((uintptr_t)indirect_buf), 1, dir.L1indirect + i);
            for (j = 0; j < SECTOR_SIZE / sizeof(uint32_t); j++) {
                block_id = indirect_buf[j];
                if (block_id == 0)
                    continue;
                for (k = 0; k < SEC_PER_BLK; k++) {
                    ls_print_sector(block_id + k, option);
                }
            }
        }
    }

    // 3. L2 Indirect
    if (dir.L2indirect && dir.isize > (FS_DIRECT_NUM + BLOCK_SIZE / sizeof(uint32_t)) * BLOCK_SIZE) {
        for (i = 0; i < SEC_PER_BLK; i++) {
            bios_sd_read(kva2pa((uintptr_t)indirect_buf), 1, dir.L2indirect + i);
            for (j = 0; j < SECTOR_SIZE / sizeof(uint32_t); j++) {
                uint32_t l1_idx_lba = indirect_buf[j];
                if (l1_idx_lba == 0)
                    continue;

                uint32_t l1_idx_buf[SECTOR_SIZE / sizeof(uint32_t)];
                for (k = 0; k < SEC_PER_BLK; k++) {
                    bios_sd_read(kva2pa((uintptr_t)l1_idx_buf), 1, l1_idx_lba + k);
                    for (int m = 0; m < SECTOR_SIZE / sizeof(uint32_t); m++) {
                        block_id = l1_idx_buf[m];
                        if (block_id == 0)
                            continue;
                        for (int n = 0; n < SEC_PER_BLK; n++) {
                            ls_print_sector(block_id + n, option);
                        }
                    }
                }
            }
        }
    }

    if (option != 1)
        printk("\n");
    return 0; // do_ls succeeds
}

int do_touch(char *path) {
    uint32_t parent_ino = 0;
    char filename[MAX_FILE_NAME_LEN];
    if (get_parent_dir(path, &parent_ino, filename) != 0)
        return -1; // Parent not found

    // Check if exists
    if (lookup_entry(parent_ino, filename) != 0xFFFFFFFF)
        return 0; // Already exists

    uint32_t new_ino = alloc_ino();
    if (new_ino == 0 || new_ino >= MAX_FILE_NUM) {
        printk("[ERROR] No free inode available!\n");
        return -1;
    }

    inode_t new_inode;
    bzero(&new_inode, sizeof(inode_t));
    new_inode.ino   = new_ino;
    new_inode.itype = FD_FILE;
    new_inode.ilink = 1;
    new_inode.isize = 0; // Empty file

    sync_inode(new_ino, &new_inode);
    add_dentry(parent_ino, new_ino, filename);
    return 0; // do_touch succeeds
}

int do_cat(char *path) {
    // TODO [P6-task2]: Implement do_cat

    return 0; // do_cat succeeds
}

int do_open(char *path, int mode) {
    // TODO [P6-task2]: Implement do_open

    return 0; // return the id of file descriptor
}

int do_read(int fd, char *buff, int length) {
    // TODO [P6-task2]: Implement do_read

    return 0; // return the length of trully read data
}

int do_write(int fd, char *buff, int length) {
    // TODO [P6-task2]: Implement do_write

    return 0; // return the length of trully written data
}

int do_close(int fd) {
    // TODO [P6-task2]: Implement do_close

    return 0; // do_close succeeds
}

int do_ln(char *src_path, char *dst_path) {
    // TODO [P6-task2]: Implement do_ln

    return 0; // do_ln succeeds
}

int do_rm(char *path) {
    // TODO [P6-task2]: Implement do_rm

    return 0; // do_rm succeeds
}

int do_lseek(int fd, int offset, int whence) {
    // TODO [P6-task2]: Implement do_lseek

    return 0; // the resulting offset location from the beginning of the file
}
