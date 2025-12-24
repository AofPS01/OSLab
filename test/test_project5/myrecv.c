#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define FILE_SIZE (1 << 17) // 131072 bytes
// #define EACH_RECV_SIZE (1 << 11) // 2048 > 1500 (MTU)

char file[FILE_SIZE];

uint16_t fletcher16(uint8_t *data, int n) {
    uint16_t sum1 = 0;
    uint16_t sum2 = 0;

    for (int i = 0; i < n; i++) {
        sum1 = (sum1 + data[i]) % 0xff;
        sum2 = (sum2 + sum1) % 0xff;
    }

    return (sum2 << 8) | sum1;
}

int main(int argc, char *argv[]) {
    int linepos = 0;
    int localfile = 0;
    while (--argc) {
        ++argv;
        if (strncmp("-l", *argv, 2) == 0)
            linepos = atoi(*argv + 2);
        else if (strncmp("-f", *argv, 2) == 0)
            localfile = sizeof(int);
    }
    sys_move_cursor(0, linepos);
    int size = FILE_SIZE;
    sys_net_recv_stream(file, &size);
    printf("Fletcher16 checksum: 0x%x\n", fletcher16((uint8_t *)(file + localfile), size - localfile));
    return 0;
}