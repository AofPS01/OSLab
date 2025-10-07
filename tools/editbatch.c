#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TASK_NAME_MAXLEN 16
#define BATCH_TASK_MAXNUM 32
#define BATCHFILE "./.batch"

typedef struct {
    char batchname[TASK_NAME_MAXLEN];   // batchname[15] = batch tasks num
} batch_name_t; // each task name occupies 16 bytes
batch_name_t batches[BATCH_TASK_MAXNUM];

static inline void read();
static inline void write();

int main(){
    char op[20];
    while (1){
        scanf("%s", op);
        if (strcmp(op, "read") == 0 || strcmp(op, "r") == 0){
            read();
        }
        else if (strcmp(op, "write") == 0 || strcmp(op, "w") == 0){
            write();
        }
        else if (strcmp(op, "exit") == 0 || strcmp(op, "e") == 0
              || strcmp(op, "quit") == 0 || strcmp(op, "q") == 0){
            printf("See you next time!\n");
            break;
        }
        else {
            printf("Invalid command! Please enter again.\n");
            printf("read (r): read batch file\n");
            printf("write (w): write batch file\n");
            printf("exit/quit (e/q): exit program\n");
            continue;
        }
    }
    return 0;
}

static inline void read(){
    FILE *fp = fopen(BATCHFILE, "r");
    if (fp != NULL) {
        fread(batches, sizeof(batch_name_t), BATCH_TASK_MAXNUM, fp);  // Read up to 32 task names
        fclose(fp);
    }
    else {
        printf("No batch file found, you can create a batch file.\n");
        return;
    }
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
