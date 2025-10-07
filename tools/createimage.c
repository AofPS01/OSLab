#include <assert.h>
#include <elf.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define IMAGE_FILE "./image"
#define ARGS "[--extended] [--vm] <bootblock> <executable-file> ..."

#define SECTOR_SIZE 512
#define BOOT_LOADER_SIG_OFFSET 0x1fe
#define OS_SIZE_LOC (BOOT_LOADER_SIG_OFFSET - 2)    //short os_size stored at 0x1fc
#define BOOT_LOADER_SIG_1 0x55
#define BOOT_LOADER_SIG_2 0xaa
// define in p1-task4
#define TASK_NAME_MAXLEN 16
#define TASK_NUM_LOC 0x1f8  // int tasknum stored at 0x1f8
#define TASK_INFO_LOC 0x1f4 // task info array stored at 0x1f4
#define BATCH_TASK_MAXNUM 32
#define FILE_STORE_FLAG 0x1f0
// regard it as an unsigned int number (4 bytes)
// bit 0 : whether there is a batch file (1: yes, 0: no)

#define NBYTES2SEC(nbytes) (((nbytes) / SECTOR_SIZE) + ((nbytes) % SECTOR_SIZE != 0))

/* TODO: [p1-task4] design your own task_info_t */
typedef struct {
    int store_addr; // physical address to load the task (4 bytes)
    int task_size;  // max is 2GB, 4 bytes
    uint64_t entry; // entry point of the task (8 bytes)
    char task_name[TASK_NAME_MAXLEN];
} task_info_t;  // occupies 32 bytes

typedef struct {
    char batchname[TASK_NAME_MAXLEN];   // batchname[15] = batch tasks num
} batch_name_t; // each task name occupies 16 bytes

// typedef struct {
//     batch_name_t tasks[BATCH_TASK_MAXNUM];
// } batch_file_t;

#define TASK_MAXNUM 16
static task_info_t taskinfo[TASK_MAXNUM];
// static batch_file_t batchfile;
static batch_name_t batches[BATCH_TASK_MAXNUM];
static unsigned int flag = 0;

/* structure to store command line options */
static struct {
    int vm;
    int extended;
} options;

/* prototypes of local functions */
static void create_image(int nfiles, char *files[]);
static void error(char *fmt, ...);
static void read_ehdr(Elf64_Ehdr *ehdr, FILE *fp);
static void read_phdr(Elf64_Phdr *phdr, FILE *fp, int ph, Elf64_Ehdr ehdr);
static uint64_t get_entrypoint(Elf64_Ehdr ehdr);
static uint32_t get_filesz(Elf64_Phdr phdr);
static uint32_t get_memsz(Elf64_Phdr phdr);
static void write_segment(Elf64_Phdr phdr, FILE *fp, FILE *img, int *phyaddr);
static void write_padding(FILE *img, int *phyaddr, int new_phyaddr);
static void write_img_info(int *phyaddr, int nbytes_kernel, task_info_t *taskinfo,
                           int tasknum, FILE *img);

int main(int argc, char **argv)
{
    char *progname = argv[0];

    /* process command line options */
    options.vm = 0;
    options.extended = 0;
    while ((argc > 1) && (argv[1][0] == '-') && (argv[1][1] == '-')) {
        char *option = &argv[1][2];

        if (strcmp(option, "vm") == 0) {
            options.vm = 1;
        } else if (strcmp(option, "extended") == 0) {
            options.extended = 1;
        } else {
            error("%s: invalid option\nusage: %s %s\n", progname,
                  progname, ARGS);
        }
        argc--;
        argv++;
    }
    if (options.vm == 1) {
        error("%s: option --vm not implemented\n", progname);
    }
    if (argc < 3) {
        /* at least 3 args (createimage bootblock main) */
        error("usage: %s %s\n", progname, ARGS);
    }
    create_image(argc - 1, argv + 1);
    return 0;
}

/* TODO: [p1-task4] assign your task_info_t somewhere in 'create_image' */
static void create_image(int nfiles, char *files[])
{
    int tasknum = nfiles - 3; // number of tasks, except bootblock, kernel and .batch
    int nbytes_kernel = 0;
    int phyaddr = 0;
    FILE *fp = NULL, *img = NULL;
    Elf64_Ehdr ehdr;
    Elf64_Phdr phdr;

    /* open the image file */
    img = fopen(IMAGE_FILE, "w");
    assert(img != NULL);

    /* for each input file */
    for (int fidx = 0; fidx < nfiles; ++fidx) {

        int taskidx = fidx - 2; // for bootloader and kernel are in front of tasks, while .batch is at last

        /* open input file */
        fp = fopen(*files, "r");
        assert(fp != NULL);

        if (strcmp(*files, ".batch") == 0){
            // there is a batch file
            flag |= 0x1; // set bit 0 to 1
            int ch;
            while (ch = fgetc(fp), (ch <= 126 && ch >= 32));
            memset(batches, ch, sizeof(batches));   // set all to task num
            fclose(fp);
            files++;
            continue;
        }

        /* read ELF header */
        read_ehdr(&ehdr, fp);
        printf("0x%04lx: %s\n", ehdr.e_entry, *files);

        /* prepare task info to write */
        if (taskidx >= 0 && taskidx < TASK_MAXNUM) {
            taskinfo[taskidx].store_addr = phyaddr;
            taskinfo[taskidx].task_size = 0; // to be updated when writing segments
            taskinfo[taskidx].entry = get_entrypoint(ehdr);
            strncpy(taskinfo[taskidx].task_name, *files, TASK_NAME_MAXLEN - 1);
            taskinfo[taskidx].task_name[TASK_NAME_MAXLEN - 1] = '\0';
        }

        /* for each program header */
        for (int ph = 0; ph < ehdr.e_phnum; ph++) {

            /* read program header */
            read_phdr(&phdr, fp, ph, ehdr);

            if (phdr.p_type != PT_LOAD) continue;

            /* write segment to the image */
            write_segment(phdr, fp, img, &phyaddr);

            /* update nbytes_kernel */
            if (strcmp(*files, "main") == 0) {
                nbytes_kernel += get_filesz(phdr);
            }
            /* update task size */
            else if (taskidx >= 0 && taskidx < TASK_MAXNUM) {
                taskinfo[taskidx].task_size += get_filesz(phdr);
            }
        }

        /* write padding bytes */
        /**
         * TODO:
         * 1. [p1-task3] do padding so that the kernel and every app program
         *  occupies the same number of sectors
         * 2. [p1-task4] only padding bootblock is allowed!
         */
        if (strcmp(*files, "bootblock") == 0) {
            write_padding(img, &phyaddr, SECTOR_SIZE);
        }
        fclose(fp);
        files++;
    }
    // write_padding(img, &phyaddr, NBYTES2SEC(phyaddr) * SECTOR_SIZE);
    write_img_info(&phyaddr, nbytes_kernel, taskinfo, tasknum, img);

    fclose(img);
}

static void read_ehdr(Elf64_Ehdr * ehdr, FILE * fp)
{
    int ret;

    ret = fread(ehdr, sizeof(*ehdr), 1, fp);
    assert(ret == 1);
    assert(ehdr->e_ident[EI_MAG1] == 'E');
    assert(ehdr->e_ident[EI_MAG2] == 'L');
    assert(ehdr->e_ident[EI_MAG3] == 'F');
}

static void read_phdr(Elf64_Phdr * phdr, FILE * fp, int ph,
                      Elf64_Ehdr ehdr)
{
    int ret;

    fseek(fp, ehdr.e_phoff + ph * ehdr.e_phentsize, SEEK_SET);
    ret = fread(phdr, sizeof(*phdr), 1, fp);
    assert(ret == 1);
    if (options.extended == 1) {
        printf("\tsegment %d\n", ph);
        printf("\t\toffset 0x%04lx", phdr->p_offset);
        printf("\t\tvaddr 0x%04lx\n", phdr->p_vaddr);
        printf("\t\tfilesz 0x%04lx", phdr->p_filesz);
        printf("\t\tmemsz 0x%04lx\n", phdr->p_memsz);
    }
}

static uint64_t get_entrypoint(Elf64_Ehdr ehdr)
{
    return ehdr.e_entry;
}

static uint32_t get_filesz(Elf64_Phdr phdr)
{
    return phdr.p_filesz;
}

static uint32_t get_memsz(Elf64_Phdr phdr)
{
    return phdr.p_memsz;
}

static void write_segment(Elf64_Phdr phdr, FILE *fp, FILE *img, int *phyaddr)
{
    if (phdr.p_memsz != 0 && phdr.p_type == PT_LOAD) {
        /* write the segment itself */
        /* NOTE: expansion of .bss should be done by kernel or runtime env! */
        if (options.extended == 1) {
            printf("\t\twriting 0x%04lx bytes@0x%04x-0x%04lx\n", phdr.p_filesz, *phyaddr, *phyaddr + phdr.p_filesz - 1);
        }
        fseek(fp, phdr.p_offset, SEEK_SET);
        while (phdr.p_filesz-- > 0) {
            fputc(fgetc(fp), img);
            (*phyaddr)++;
        }
    }
}

static void write_padding(FILE *img, int *phyaddr, int new_phyaddr)
{
    if (options.extended == 1 && *phyaddr < new_phyaddr) {
        printf("\t\tNow phyaddr is 0x%04x.\n", *phyaddr);
        printf("\t\twrite 0x%04x bytes for padding\n", new_phyaddr - *phyaddr);
    }
    fseek(img, *phyaddr, SEEK_SET);
    while (*phyaddr < new_phyaddr) {
        fputc(0, img);
        (*phyaddr)++;
    }
}

static void write_img_info(int *phyaddr, int nbytes_kernel, task_info_t *taskinfo,
                           int tasknum, FILE * img)
{
    // TODO: [p1-task3] & [p1-task4] write image info to some certain places
    // NOTE: os size, information about app-info sector(s) ...

    // 1. Calculate OS (Kernel) size in sectors
    // nbytes_kernel is the byte count of the kernel.
    // The bootloader needs to know how many sectors to load for the kernel.
    int nsectors_kernel = NBYTES2SEC(nbytes_kernel);
    short os_size = (short) nsectors_kernel; // short is 16-bit
    
    // 2. Write OS Size (kernel sectors) to OS_SIZE_LOC (0x1fc)
    fseek(img, OS_SIZE_LOC, SEEK_SET);
    fwrite(&os_size, sizeof(short), 1, img); // Write 2 bytes (short)

    // 3. Write Tasknum to TASK_NUM_LOC (0x1f8)
    fseek(img, TASK_NUM_LOC, SEEK_SET);
    fwrite(&tasknum, sizeof(int), 1, img); // Write 4 bytes

    // 4. Write Task Info Starting from TASK_INFO_LOC (0x1f4)
    fseek(img, TASK_INFO_LOC, SEEK_SET);
    fwrite(phyaddr, sizeof(int), 1, img); // Write 4 bytes

    // 5. Write File Store Flag to FILE_STORE_FLAG (0x1f0)
    fseek(img, FILE_STORE_FLAG, SEEK_SET);
    fwrite(&flag, sizeof(unsigned int), 1, img); // Write 4 bytes

    // 6. Write Task Info Array
    fseek(img, *phyaddr, SEEK_SET);
    fwrite(taskinfo, sizeof(task_info_t), tasknum, img); // Write tasknum * 32 bytes

    // 7. Write Batch File After Task Info Array, occupies most BATCH_TASK_MAXNUM * TASK_NAME_MAXLEN bytes, here is 512 bytes
    *phyaddr += tasknum * sizeof(task_info_t);
    printf("tasknum = %d, 0x%x\n", tasknum, *phyaddr);
    const char *batch_filename = ".batch";
    FILE *batch_fp = fopen(batch_filename, "r");
    if (batch_fp != NULL) {
        fread(batches, sizeof(batch_name_t), BATCH_TASK_MAXNUM, batch_fp);  // Read up to 32 task names
        fseek(img, *phyaddr, SEEK_SET);
        fwrite(batches, sizeof(batch_name_t), BATCH_TASK_MAXNUM, img); // Write 512 bytes
        *phyaddr += BATCH_TASK_MAXNUM * sizeof(batch_name_t);

        // Optionally, write actual batch file content to image
        int ch = (int)((unsigned char)(batches[0].batchname[TASK_NAME_MAXLEN - 1])); // last byte of first task name stores task num
        char charc;
        if (ch == 255) printf("No valid batch tasks found in .batch file\n");
        else {
            printf("Batch tasks total number: %d\n", ch + 1);
            int i = 0, j = 0;
            for (i = 0; i <= ch; ++i) {
                printf("%d. ", i + 1);
                while (charc = batches[i].batchname[j], charc >= 32 && charc <= 126) {
                    putchar(charc);
                    j++;
                }
                j = 0;
                putchar('\n');
            }
        }
        fclose(batch_fp);
    } else {
        printf("No batch file found, skipping batch file write\n");
    }

    // 8. Write Boot Signature (0x55aa) to BOOT_LOADER_SIG_OFFSET (0x1fe)
    fseek(img, BOOT_LOADER_SIG_OFFSET, SEEK_SET);
    fputc(BOOT_LOADER_SIG_1, img); // Write 0x55
    fputc(BOOT_LOADER_SIG_2, img); // Write 0xaa
    
    printf("os_size: %u bytes, %hu sectors\n", (int)nbytes_kernel, os_size);
    printf("tasknum: %hu\n", tasknum);
    printf("Image creation completed, total size: %d bytes\n", *phyaddr);
}

/* print an error message and exit */
static void error(char *fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    if (errno != 0) {
        perror(NULL);
    }
    exit(EXIT_FAILURE);
}
