#ifndef __INCLUDE_OS_FS_H__
#define __INCLUDE_OS_FS_H__

#include <type.h>

/* macros of file system */
#define SUPERBLOCK_MAGIC 0xFACEABED // magic number of the file system, meaning is "face a bed"
#define NUM_FDESCS 16
#define MAX_FILE_NAME_LEN 28
#define ROOT_INO_ZERO 1       // if defined, root inode number is 0; else it'll defined by OS when mkfs
#define FS_START_SEC 512      // starting sector of file system on the whole image
#define FS_TOTAL_SECS 1048576 // total sectors of file system, 512MB + 2 sectors for bootblock and superblock
#define FS_DIRECT_NUM 10      // number of direct pointers in inode
#define MAX_FILE_NUM 4096     // maximum number of files supported by the file system, occupies 64 data blocks for inode table
#define BLOCK_SIZE 4096
#define SEC_PER_BLK 8
#define INODE_PER_SEC 8 // number of inodes per sector = 512 / 64

/* data structures of file system */

typedef enum {
    FD_FILE,
    FD_DIRECTORY,
} file_type_t;
// 超级块设计为：一经创建，成员不再改变
typedef struct superblock {
    // TODO [P6-task1]: Implement the data structure of superblock
    uint32_t magic;        // magic number
    uint32_t fs_lba_base;  // starting LBA of the file system, counting by sectors
    uint32_t fs_sec_const; // total number of sectors of the file system
    uint32_t inode_const;  // total number of inodes

    uint32_t block_bm_lba;   // starting LBA of block bitmap
    uint32_t block_bm_sects; // number of sectors of block bitmap，该bitmap记录数据块而非扇区的使用情况

    uint32_t inode_bm_lba;   // starting LBA of inode bitmap
    uint32_t inode_bm_sects; // number of sectors of inode bitmap

    uint32_t inode_tb_lba;   // starting LBA of inode table
    uint32_t inode_tb_sects; // number of sectors of inode table

    uint32_t data_start_lba; // starting LBA of data blocks
#if ROOT_INO_ZERO
    uint8_t padding[468]; // padding to make superblock occupy 512 bytes
#else
    uint32_t root_inode_ino; // inode number of root directory
    uint8_t padding[464];    // padding to make superblock occupy 512 bytes
#endif
} __attribute__((packed)) superblock_t; // max is 512 bytes

// 目录项，文件名最长 28 字节(含'\0') + 4 字节 inode 编号 = 32 字节
typedef struct dentry {
    // TODO [P6-task1]: Implement the data structure of directory entry
    char filename[MAX_FILE_NAME_LEN]; // file name
    uint32_t ino;                     // inode number
} dentry_t;

// inode 设计为：文件大小、类型、硬链接数等元信息存放在 inode 结构体中，数据块指针也存放在 inode 结构体中
typedef struct inode {
    // TODO [P6-task1]: Implement the data structure of inode
    uint32_t ino;   // inode number
    uint32_t itype; // file type
    uint32_t isize; // size of the file in bytes
    uint32_t ilink; // link count
    // 指针存储绝对扇区地址，步进为 8 扇区（即一个数据块）
    uint32_t isectors[FS_DIRECT_NUM]; // 直接指针，指向 4KB 数据块
    uint32_t L1indirect;              // 一级间接指针，指向一个 4KB 数据块，该数据块中存放数据块指针
    uint32_t L2indirect;              // 二级间接指针，指向一个 4KB 数据块，该数据块中存放一级间接指针

} inode_t; // 目前共 64 bytes，一个数据块可存放 64 个 inode

// 目录结构，存放于内存中
typedef struct dir {
    struct inode *inode;
    uint32_t dir_pos;     // 记录在目录内的偏移
    uint8_t dir_buf[512]; // 目录的数据缓存
} dir_t;

// 文件描述符结构
typedef struct fdesc {
    // TODO [P6-task2]: Implement the data structure of file descriptor
    struct inode *fd_inode; // pointer to the inode of the file
    uint32_t fd_pos;        // read/write position in the file
    uint32_t fd_flag;       // file descriptor flags
} fdesc_t;

/* modes of do_open */
#define O_RDONLY 1 /* read only open */
#define O_WRONLY 2 /* write only open */
#define O_RDWR 3   /* read/write open */

/* whence of do_lseek */
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

/* fs function declarations */
extern int do_mkfs(void);
extern int do_statfs(void);
extern int do_cd(char *path);
extern int do_mkdir(char *path);
extern int do_rmdir(char *path);
extern int do_ls(char *path, int option);
extern int do_touch(char *path);
extern int do_cat(char *path);
extern int do_open(char *path, int mode);
extern int do_read(int fd, char *buff, int length);
extern int do_write(int fd, char *buff, int length);
extern int do_close(int fd);
extern int do_ln(char *src_path, char *dst_path);
extern int do_rm(char *path);
extern int do_lseek(int fd, int offset, int whence);

// used for kernel init
extern void check_fs(void);

#endif