#include <stdio.h>
#include <unistd.h>

#define OFFSET (1 << 27)

static char buff[64];

int main(void) {
    sys_move_cursor(0, 0);
    printf("------------Write-----------\n");
    int fd1 = sys_open("big.a", O_WRONLY);

    // write 'hello world!' * 10
    for (int i = 0; i < 10; i++) {
        sys_write(fd1, "hello world!\n", 13);
    }
    printf("Write \"hello world!\\n\" 10 times to big.a\n");

    sys_lseek(fd1, OFFSET, SEEK_SET);

    printf("Will write \"abc\" at offset 134217728 (128MB)\n");

    sys_write(fd1, "abc", 3);

    sys_close(fd1);

    printf("------------Read-----------\n");
    int fd2 = sys_open("big.a", O_RDONLY);
    sys_read(fd2, buff, 13);
    for (int j = 0; j < 13; j++) {
        printf("%c", buff[j]);
    }
    printf("\n");

    sys_lseek(fd2, OFFSET, SEEK_SET);
    sys_read(fd2, buff, 3);
    printf("Read 3 bytes at offset 134217728 (128MB): ");
    for (int j = 0; j < 3; j++) {
        printf("%c", buff[j]);
    }
    printf("\n");

    sys_close(fd2);

    return 0;
}