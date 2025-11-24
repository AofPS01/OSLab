// #ifndef __SELF_H__
// #define __SELF_H__

// #include <os/kernel.h>

// #define BOOT_ADDR 0x50200000 // boot block load address
// #define KERNEL_BUF_ADDR 0x52180000
// #define KERNEL_BUF_SIZE 0x10000 // 64KB for kernel buffer, only right for 1 terminal now
// #define PIPE_ADDR 0x52190000    // 0x52190000 - 0x521a0000, 64KB for pipe
// #define PIPE_SIZE 0x10000       // 64KB for pipe
// #define GENERAL_SIZE 0x10000    // 64KB for general use, each gap
// #define BATCH_TASK_MAXNUM 32    // max number of tasks in batch file
// #define BATCH_TASK_NAME_MAXLEN 16

// typedef struct {
//     char batchname[BATCH_TASK_NAME_MAXLEN];   // batchname[15] = batch tasks num
// } batch_name_t; // each task name occupies 16 bytes

// int  inputd();          // int decimal input
// int  inputdn();         // int decimal input with no echo
// int  inputc();          // char input
// int  inputcn();         // char input with no echo
// void inputsmax(char *str, int maxlen); // string input with max length, safe version

// void outputc(char ch);  // char output
// void outputd(int num);  // int decimal output
// void newline();         // print newline

// void printd(char *str, int num);    // print string and then print decimal
// void prints(char *str, char *s);    // print string and then print string
// void println(char *str);            // print string and then print newline
// void print(char *str);              // print string
// char *anl(char *str);   // append newline to string

// void itoa(char *buf, int num);              // int to ascii string
// void atoi(char *buf, int *num);             // ascii string to int
// void itoab(char *buf, int num, int base);   // int to ascii string with base

// void clr();         // clear screen
// void backspace();   // backspace
// void alarm();       // bell
// void help();        // help

// void batch(char *op);   // help for batch engine
// int  get_batch_num(char *name);
// void get_batch_name(char *ret, char *name);

// #endif//__SELF_H__