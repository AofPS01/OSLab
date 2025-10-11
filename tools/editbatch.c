#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define TASK_NAME_MAXLEN 16
#define BATCH_TASK_MAXNUM 32
#define SECTOR_SIZE 512
#define TASK_INFO_LOC 0x1f4
#define TASK_NUM_LOC 0x1f8
#define FILE_STORE_FLAG 0x1f0
#define BATCHFILE "./.batch"
#define imagefile "./build/image"

typedef struct {
    int store_addr; // physical address to load the task (4 bytes)
    int task_size;  // max is 2GB, 4 bytes
    uint64_t entry; // entry point of the task (8 bytes)
    char task_name[TASK_NAME_MAXLEN];
} task_info_t;  // occupies 32 bytes
typedef struct {
    char batchname[TASK_NAME_MAXLEN];   // batchname[15] = batch tasks num
} batch_name_t; // each task name occupies 16 bytes
batch_name_t batches[BATCH_TASK_MAXNUM];

static inline void storeinfo();
static inline int  imageinfoget();
static inline void read();
static inline void write();
static inline void imageread();
static inline void imagewrite();

int main(){
    char op[20];
    while (1){
        scanf("%s", op);
        if (strcmp(op, "read") == 0 || strcmp(op, "r") == 0){
            storeinfo();
            read();
        }
        else if (strcmp(op, "image read") == 0 || strcmp(op, "ir") == 0){
            imageread();
        }
        else if (strcmp(op, "write") == 0 || strcmp(op, "w") == 0){
            write();
        }
        // else if (strcmp(op, "image write") == 0 || strcmp(op, "iw") == 0){
        //     imagewrite();
        // }
        else if (strcmp(op, "exit") == 0 || strcmp(op, "e") == 0
              || strcmp(op, "quit") == 0 || strcmp(op, "q") == 0){
            printf("See you next time!\n");
            break;
        }
        else {
            printf("Invalid command! Please enter again.\n");
            printf("read (r): read batch file\n");
            printf("image read (ir): read batch file from image\n");
            printf("write (w): write batch file\n");
            printf("exit/quit (e/q): exit program\n");
            continue;
        }
    }
    return 0;
}

static inline void storeinfo(){
    FILE *fp = fopen(BATCHFILE, "r");
    if (fp != NULL) {
        fread(batches, sizeof(batch_name_t), BATCH_TASK_MAXNUM, fp);  // Read up to 32 task names
        fclose(fp);
    }
    else {
        printf("No batch file found, you can create a batch file.\n");
        return;
    }
}

static inline int imageinfoget(){
    FILE *fp = fopen(imagefile, "r");
    if (fp == NULL) {
        printf("No image file found, you can create an image file.\n");
        fclose(fp);
        return -1;
    }
    int flag, tasknum, taskaddr, batchaddr;
    fseek(fp, FILE_STORE_FLAG, SEEK_SET); // set to flag position
    fread(&flag, sizeof(int), 1, fp);
    if ((flag & 0x1) == 0) {
        printf("No batch file stored in image file.\n");
        fclose(fp);
        return 0;
    }
    fseek(fp, TASK_NUM_LOC, SEEK_SET); // set to tasknum position
    fread(&tasknum, sizeof(int), 1, fp);
    fseek(fp, TASK_INFO_LOC, SEEK_SET); // set to taskinfo position
    fread(&taskaddr, sizeof(int), 1, fp);
    batchaddr = taskaddr + tasknum * sizeof(task_info_t);
    fseek(fp, batchaddr, SEEK_SET); // set to batch file position
    fread(batches, sizeof(batch_name_t), BATCH_TASK_MAXNUM, fp);  // Read up to 32 task names
    fclose(fp);
    return batchaddr;
}

static inline void read(){
    int ch = (int)((unsigned char)(batches[0].batchname[TASK_NAME_MAXLEN - 1])); // last byte of first task name stores task num
    char charc;
    if (ch == 255) ch = 0, printf("No valid batch tasks found in .batch file\n");
    else {
        ch++;
        printf("Batch tasks total number: %d\n", ch);
        printf("Batch tasks are:\n");
        int i = 0, j = 0;
        for (i = 0; i < ch; ++i) {
            printf("%d. ", i + 1);
            while (charc = batches[i].batchname[j], charc >= 32 && charc <= 126) {
                putchar(charc);
                j++;
            }
            j = 0;
            putchar('\n');
        }
    }
}

static inline void write(){
    FILE *fp = fopen(BATCHFILE, "w");
    if (fp == NULL) {
        printf("Failed to open .batch for writing!\n");
        return;
    }
    int n;
write_again:
    printf("Enter the number of tasks in the batch (max %d): ", BATCH_TASK_MAXNUM);
    scanf("%d", &n);
    if (n == 0) {
        memset(batches, 0xff, sizeof(batches));   // set all to 0xff, which equals to 0
        fwrite(batches, sizeof(batch_name_t), BATCH_TASK_MAXNUM, fp); // Write 512 bytes
        printf("No tasks to write, make an \"empty\" file.\n");
        fclose(fp);
        return;
    }
    else if (n < 1 || n > BATCH_TASK_MAXNUM) {
        printf("Invalid number of tasks! It should be between 1 and %d.\n", BATCH_TASK_MAXNUM);
        goto write_again;
    }
    memset(batches, n - 1, sizeof(batches));   // set all to task num
    printf("Enter the names of the %d tasks (each name max %d characters):\n", n, TASK_NAME_MAXLEN - 1);
    int i = 0;
    char temp[TASK_NAME_MAXLEN];
    for (i = 0; i < n; ++i) {
        printf("Task %d: ", i + 1);
        scanf("%s", temp);
        strncpy(batches[i].batchname, temp, strlen(temp));
    }
    fwrite(batches, sizeof(batch_name_t), BATCH_TASK_MAXNUM, fp); // Write 512 bytes
    fclose(fp);
    printf("Batch file written successfully!\n");
}

static inline void imageread(){
    imageinfoget();
    read();
}

static inline void imagewrite(){
    int batchaddr = imageinfoget();
    if (batchaddr == -1) {
        printf("Failed to get image info.\n");
    }
    if (batchaddr == 0) {
        printf("No batch file stored in image file, cannot write batch file to image.\n");
        return;
    }
}
