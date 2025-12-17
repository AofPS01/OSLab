#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define PGSIZE 4096
#define START_ADDR 0x10000000
#define TESTNUMS 150

int main(int argc, char *argv[]) {
    printf("swap test program started\n");
    char *p = (char *)START_ADDR;
    for (int i = 0; i < TESTNUMS; i++) {
        // printl("access address: 0x%x\n", p);
        p[0] = 'a' + (i % 26);
        p += PGSIZE;
    }
    int flag = 1;
    char *q = (char *)START_ADDR;
    for (int i = 0; i < TESTNUMS; i++) {
        // printl("check address: 0x%x\n", q);
        if (q[0] != 'a' + (i % 26)) {
            printf("swap test failed at address 0x%x: expected %c, got %c\n",
                   q, 'a' + (i % 26), q[0]);
            flag = 0;
            break;
        }
        q += PGSIZE;
    }
    if (flag)
        printf("swap test passed!\n");
    printf("swap test program ended\n");
    return 0;
}