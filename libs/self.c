// #include <os/self.h>
// #include <os/string.h>

// int inputcn()    // char input with no echo
// {
//     int ch = -1;
//     while (ch = bios_getchar(), ch == -1);
//     return ch;
// }

// int inputc()     // char input 
// {
//     int ch = -1;
//     while (ch = bios_getchar(), ch == -1);
//     bios_putchar(ch);
//     return ch;
// }

// int inputdn()   // int decimal input with no echo
// {
//     int ch;
//     int flag = 1;
//     int num = 0;
//     while (1) {
//         ch = bios_getchar();
//         if (ch == -1) continue;
//         else if (ch == '-') {
//             flag = -flag;
//         }
//         else if (ch >= '0' && ch <= '9') {
//             num = (num) * 10 + (ch - '0');
//         }
//         else if (ch == '\n' || ch == '\r') {
//             break;
//         }
//         else if (ch == 27) {   // Escape
//             num = -1;
//             break;
//         }
//         else if (ch == 127) { // Backspace
//             if (num > 0) {
//                 num /= 10;
//             }
//             else bios_putstr("\a"); // actually it doesn't bell
//         }
//         else {
//             bios_putstr("\a"); // actually it doesn't bell
//         }
//     }
//     return num * flag;
// }

// int inputd()    // int decimal input
// {
//     int ch;
//     int flag = 1;
//     int num = 0;
//     while (1) {
//         ch = bios_getchar();
//         if (ch == -1) continue;
//         else if (ch == '-') {
//             flag = -flag;
//             bios_putchar(ch);
//         }
//         else if (ch >= '0' && ch <= '9') {
//             bios_putchar(ch);
//             num = (num) * 10 + (ch - '0');
//         }
//         else if (ch == '\n' || ch == '\r') {
//             bios_putstr("\n\r");
//             break;
//         }
//         else if (ch == 27) {   // Escape
//             num = -1;
//             bios_putstr("\n\r^[Escape] Cancelled\n\r");
//             break;
//         }
//         else if (ch == 127) { // Backspace
//             if (num > 0) {
//                 num /= 10;
//                 bios_putstr("\b \b");
//             }
//             else bios_putstr("\a"); // actually it doesn't bell
//         }
//         else {
//             bios_putstr("\a"); // actually it doesn't bell
//         }
//     }
//     return num * flag;
// }

// void inputsmax(char *strbuf, int maxlen) // string input
// {
//     int pos = 0;
//     int ch;
//     while (1) {
//         ch = bios_getchar();
//         if (ch == -1) continue;
//         else if (ch == '\n' || ch == '\r') {
//             strbuf[pos] = '\0';
//             bios_putstr("\n\r");
//             break;
//         }
//         else if (ch == 27) {   // Escape
//             strbuf[0] = '\0';
//             bios_putstr("\n\r^[Escape] Cancelled\n\r");
//             break;
//         }
//         else if (ch == 127 || ch == 8) { // Backspace
//             if (pos > 0) {
//                 pos--;
//                 bios_putstr("\b \b");
//             }
//             else bios_putstr("\a"); // actually it doesn't bell
//         }
//         else if (ch >= 32 && ch <= 126) { // Printable characters
//             if (pos < maxlen - 1) {
//                 strbuf[pos++] = (char)ch;
//                 bios_putchar(ch);
//             }
//             else {
//                 bios_putstr("\n\rString buffer full!\n\r");
//                 bios_putstr(strbuf);
//             }
//         }
//         else {
//             bios_putstr("\a"); // actually it doesn't bell
//         }
//     }
// }

// void outputc(char ch) // char output
// {
//     bios_putchar(ch);
// }

// void outputd(int num) // int decimal output
// {
//     if (num >= 0 && num <= 9) {
//         bios_putchar('0' + num);
//         return;
//     }
//     if (num < 0) {
//         bios_putchar('-');
//         num = -num;
//     }
//     int rev = 0, n = 0;
//     while (num > 0) {
//         rev = rev * 10 + num % 10;
//         num /= 10;
//         n++;
//     }
//     while (n-- > 0) {
//         bios_putchar(rev % 10 + '0');
//         rev /= 10;
//     }
// }

// void print(char *str){
//     bios_putstr(str);
// }
// void printd(char *str, int num){
//     int len = 0;
//     while (str[len] != '\0' || len > 256)
//     {
//         if (str[len] == '%')
//         {
//             if (str[++len] == '%')
//                 bios_putchar('%');
//             else if (str[len] == 'd')
//                 outputd(num);       // use self function, may have potential bug
//         }
//         else bios_putchar(str[len]);
//         len++;
//     }
// }
// void prints(char *str, char *s){
//     int len = 0;
//     while (str[len] != '\0' || len > 256)
//     {
//         if (str[len] == '%')
//         {
//             if (str[++len] == '%')
//                 bios_putchar('%');
//             else if (str[len] == 's')
//                 bios_putstr(s);
//         }
//         else bios_putchar(str[len]);
//         len++;
//     }
// }
// void println(char *str){
//     bios_putstr(str);
//     bios_putstr("\n\r");
// }

// char *anl(char *str){    // may have buffer overflow
//     int len = 0;
//     volatile char *cpstr = (volatile char *)KERNEL_BUF_ADDR;
//     while (len < KERNEL_BUF_SIZE && str[len] != '\0') {
//         cpstr[len] = str[len];
//         len++;
//     }
//     if (len + 2 >= KERNEL_BUF_SIZE) return str; // no space for -\0 +\n\r\0
//     cpstr[len++] = '\n';
//     cpstr[len++] = '\r';
//     cpstr[len] = '\0';
//     return (char *)cpstr;
// }

// void itoa(char *buf, int num){
//     if (num == 0) {
//         buf[0] = '0';
//         buf[1] = '\0';
//         return;
//     }
//     int flag = 1;
//     if (num < 0) {
//         flag = -1;
//         num = -num;
//     }
//     int rev = 0, n = 0;
//     while (num > 0) {
//         rev = rev * 10 + num % 10;
//         num /= 10;
//         n++;
//     }
//     if (flag == -1) {
//         buf[0] = '-';
//         buf++;
//         n++;
//     }
//     buf[n] = '\0';
//     while (n-- > 0) {
//         buf[n] = rev % 10 + '0';
//         rev /= 10;
//     }
// }

// void atoi(char *buf, int *num){
//     int i = 0;
//     int flag = 1;
//     *num = 0;
//     if (buf[0] == '-') {
//         flag = -1;
//         i++;
//     }
//     for (; buf[i] != '\0'; i++) {
//         *num = (*num) * 10 + (buf[i] - '0');
//     }
//     *num *= flag;
// }

// void itoab(char *buf, int num, int base) {
//     if (base < 2 || base > 36) {
//         buf[0] = '\0'; // Invalid base
//         return;
//     }
    
//     char *ptr = buf;
//     int is_negative = 0;
//     unsigned int temp_num;

//     if (num < 0) {
//         // 关键：安全处理 INT_MIN，将其转换为无符号数
//         if (num == 0x80000000) // C++11 (INT_MIN)
//             temp_num = (unsigned int)(-(num + 1)) + 1;
//         else temp_num = (unsigned int)(-num);
//         is_negative = 1;
//     }
//     else temp_num = (unsigned int)num;

//     if (temp_num == 0) {
//         *ptr++ = '0';
//         *ptr = '\0';
//         return;
//     }
//     while (temp_num > 0) {
//         int digit = temp_num % base;
//         if (digit < 10) *ptr++ = digit + '0';
//         else *ptr++ = digit - 10 + 'A';
//         temp_num /= base;
//     }

//     if (is_negative) *ptr++ = '-';
//     if (base == 16) {
//         *ptr++ = 'x';
//         *ptr++ = '0';
//     }
//     else if (base == 8) {
//         *ptr++ = '0';
//     }
//     else if (base == 2) {
//         *ptr++ = 'b';
//         *ptr++ = '0';
//     }

//     *ptr = '\0';

//     char *start = buf;
//     char *end = ptr - 1;

//     while (start < end) {
//         char temp = *start;
//         *start++ = *end;
//         *end-- = temp;
//     }
// }

// void clr(){
//     bios_putstr("\ec");
// }

// void newline(){
//     bios_putstr("\n\r");
// }

// void backspace(){
//     bios_putstr("\b \b");
//     // bios_putstr("\e[1D \e[1D"); // Move cursor left, print space, move cursor left again
//     // both methods above work, but the fronter one is more compatible
// }

// void alarm(){
//     bios_putstr("\a"); // actually it doesn't bell
// }

// void help(){
//     bios_putstr("h: help\n\r");
//     bios_putstr("c: clear screen\n\r");
//     bios_putstr("v: show OS version\n\r");
//     bios_putstr("p: print command buffer\n\r");
//     bios_putstr("b: start batch engine\n\r");
//     bios_putstr("l: list tasks\n\r");
//     bios_putstr(".: run task stored by \'/\'\n\r");
//     bios_putstr("/: echo and store command(temporarily)\n\r");
// }

// void batch(char *op){       // for design & code use purpose only
//     if (strcmp(op, "help") == 0) {
//         bios_putstr("Batch Engine Commands:\n\r");
//         bios_putstr("h: help\n\r");
//         bios_putstr("v: show batch engine version\n\r");
//         bios_putstr("l: list all tasks\n\r");
//         bios_putstr("p: only list tasks in batch\n\r");
//         bios_putstr("r: run tasks in batch\n\r");
//         bios_putstr("w: write back batch file to disk(once start, CAN NOT restore batch file)\n\r");
//         bios_putstr("q or ESC: quit batch engine\n\r");
//         bios_putstr("Note: You can run tasks stored in .batch file by \'.\' command in normal mode.\n\r");
//         bios_putstr("ATTENTION!!!\n\rThe batch engine does not support complex commands or arguments now.\n\r");
//     }
//     else if (strcmp(op, "version") == 0) {
//         bios_putstr("Batch Engine Version: 0.1\n\r");
//     }
// }

// int get_batch_num(char *name){
//     if (name == NULL) return -1;
//     while ((*name) >= 32 && (*name) <= 126) name++;
//     return (*name == 255) ? 0 : (int)(*name) + 1;
// }
// void get_batch_name(char *ret, char *name){
//     int i = 0;
//     while (i < BATCH_TASK_NAME_MAXLEN - 1 && name[i] >= 32 && name[i] <= 126) {
//         ret[i] = name[i];
//         i++;
//     }
//     ret[i] = '\0';
// }
