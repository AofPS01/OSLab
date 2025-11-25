#ifndef __STDLIB_H__
#define __STDLIB_H__

#include <stdint.h>
// #include <stddef.h> // for not used warning

#define RAND_MAX (INT32_MAX)

void srand(uint32_t seed);
int rand(void);

long atol(const char *str);
int atoi(const char *str);
int itoa(int num, char* str, int len, int base);
int ltoa(long num, char* str, int len, int base);

#endif