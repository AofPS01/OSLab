/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *            Copyright (C) 2018 Institute of Computing Technology, CAS
 *               Author : Han Shukai (email : hanshukai@ict.ac.cn)
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *                  The shell acts as a task running in user mode.
 *       The main function is to make system calls through the user's output.
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this
 * software and associated documentation files (the "Software"), to deal in the Software
 * without restriction, including without limitation the rights to use, copy, modify,
 * merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
 * persons to whom the Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * */

#include <stdio.h>
// #include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>

#define SHELL_BEGIN 20
#define HISTORY_COUNT 10    // history buffer size, realize as a stack  // 该功能有些复杂，暂不给予实现
#define CMD_MAXLEN 60       // max length of a command
#define MAXCMDNUM 32        // max number of commands

enum COMMANDS {
    CEXEC,
    CEXIT,
    CSLEEP,
    CKILL,
    CPS,
    CGETPID,
    CCLEAR,
    CTASKS,
    CHELP,
    INVALID
};  //define commands
typedef enum COMMANDS cmd_t;

// 后续可添加调用表实现方法
typedef long (*shell_cmd_t)(int argc, char **argv);
shell_cmd_t shellcmds[MAXCMDNUM];

cmd_t parse_cmd(char *cmdstr, int *argc, char **argv);  // 原地分隔字符串
int parse_input(char *cmd_buf, int *nowterminal);
void printhelps(void);

int main(void)
{
    sys_move_cursor(0, SHELL_BEGIN);
    printf("------------------- COMMAND -------------------\n");
    int cmd_pos = 0;
    char cmd_buf[CMD_MAXLEN] = "\0";

    pid_t pid;
    cmd_t type;
    int bg = 0;  // whether run in background
    int err = 0;
    int nowterminal = 0;

    int argc = 0;
    char *argv[16];  // max 10 arguments
    while (1)
    {
        printf("<root@UCAS_OS> # "); 
        nowterminal = 0;
        // TODO [P3-task1]: call syscall to read UART port
        cmd_pos = parse_input(cmd_buf, &nowterminal);
        if (cmd_pos == 0) continue;

        // TODO [P3-task1]: parse input
        // note: backspace maybe 8('\b') or 127(delete)
        type = parse_cmd(cmd_buf, &argc, argv);
        bg = (argc > 0 && argv[argc - 1][0] == '&' && argv[argc - 1][1] == '\0') ? 1 : 0;
        switch (type)
        {
        case CEXEC:
            if (argc < 2)
            {
                printf("Usage: exec <task_name> [args ...]\n");
                break;
            }
            pid = sys_exec(argv[1], argc - 1, argv + 1);
            if (pid)
            {
                printf("Info: execute %s successfully, pid = %d ...\n", argv[1], pid);
            }
            else
            {
                printf("Error: execute %s failed!\n", argv[1]);
                err = 1;
            }
            if (!bg && !err)
            {
                printf("task %s keep running, waiting for it to finish...\n", argv[1]);
                sys_waitpid(pid);
            }
            break;
        case CEXIT:
            // sys_exit(0); // now is unavailable
            break;
        case CSLEEP:
            if (argc != 2)
            {
                printf("Usage: sleep <time(seconds)>\n");
                break;
            }
            break;
        case CKILL:
            if (argc != 2)
            {
                printf("Usage: kill <pid>\n");
                break;
            }
            pid = atoi(argv[1]);
            if (pid == 1 || pid == 0)
            {
                printf("Error: cannot kill pid %d!\n", pid);
                break;
            }
            if (sys_kill(pid))
            {
                printf("Info: kill %d successfully.\n", pid);
            }
            else
            {
                printf("Error: kill %d failed!\n", pid);
            }
            break;
        case CPS:
            sys_ps();
            break;
        case CGETPID:
            pid = sys_getpid();
            printf("Current PID: %d\n", pid);
            break;
        case CCLEAR:
            sys_clear();
            sys_move_cursor(0, SHELL_BEGIN);
            printf("------------------- COMMAND -------------------\n");
            break;
        case CTASKS:
            sys_tasks();
            break;
        case CHELP:
            printhelps();
            break;
        default:
            printf("Invalid command: %s\n", cmd_buf);
            break;
        }
        // TODO [P3-task1]: ps, exec, kill, clear    

        /************************************************************/
        // TODO [P6-task1]: mkfs, statfs, cd, mkdir, rmdir, ls

        // TODO [P6-task2]: touch, cat, ln, ls -l, rm
        /************************************************************/
        cmd_pos = 0;
    }
    return 0;
}

cmd_t parse_cmd(char *cmdstr, int *argc, char **argv)
{
    int i = 0;
    char *p = cmdstr;
    // 分隔字符串
    while (*p != '\0')
    {
        while (isspace(*p)) p++;  // skip spaces
        if (*p == '\0') break;
        argv[i++] = p;             // record the beginning of a word
        while (*p != '\0' && !isspace(*p)) p++; // move to the end of the word
        if (*p != '\0') *p++ = '\0';  // replace space with null terminator
    }
    *argc = i;
    // identify command
    if (strcmp(argv[0], "exec")   == 0) return CEXEC;
    else if (strcmp(argv[0], "exit")   == 0) return CEXIT;
    else if (strcmp(argv[0], "sleep")  == 0) return CSLEEP;
    else if (strcmp(argv[0], "kill")   == 0) return CKILL;
    else if (strcmp(argv[0], "ps")     == 0) return CPS;
    else if (strcmp(argv[0], "getpid") == 0) return CGETPID;
    else if (strcmp(argv[0], "clear")  == 0) return CCLEAR;
    else if (strcmp(argv[0], "tasks")  == 0) return CTASKS;
    else if (strcmp(argv[0], "help")   == 0) return CHELP;
    else return INVALID;
}

int parse_input(char *cmd_buf, int *nowterminal)
{
    int ch;
    int pos = 0;
    int newline = 0;
    int unstore_backslash_num = 0;
    int backslash_pos[CMD_MAXLEN>>1] = {-1};
    while ((ch = sys_getchar()))
    {
        if (ch == -1) continue;
        if (ch < 32 || ch == 127)    // Control characters
        {
            if (ch == '\n' || ch == '\r')
            {
                if (newline)  // previous char is '\'
                {
                    newline = 0;
                    unstore_backslash_num = 0;  // 换行就无法删除了
                    backslash_pos[0] = -1;
                    printf("\n> ");
                    *nowterminal = pos;
                    continue;
                }
                cmd_buf[pos] = '\0';
                printf("\n");
                break;
            }
            else if (ch == 27)  // Escape or VT100 sequences
            {
                while ((ch = sys_getchar()))
                {
                    if (ch == -1) continue;
                    if (ch == '[')
                    {
                        while ((ch = sys_getchar()))
                        {
                            if (ch == -1) continue;
                            break;
                        }
                        break;
                    }
                    break;
                }
                pos = 0;
                cmd_buf[0] = '\0';
                printf("\n^[Escape] Cancelled\n");
                break;
            }
            else if (ch == 127 || ch == '\b')   // Backspace
            {
                if (unstore_backslash_num != 0)
                {
                    if (pos == backslash_pos[unstore_backslash_num - 1] + 1)
                    {
                        newline = 1;
                        pos--;
                        sys_write("\b");    // 删除掉未保存的 '\'
                        continue;
                    }
                    else if (pos == backslash_pos[unstore_backslash_num - 1])
                    {
                        unstore_backslash_num--;
                        newline = 0;
                        sys_write("\b");    // 删除掉未保存的 '\'
                        continue;
                    }
                }
                // 没有未保存的 '\'
                if (pos > *nowterminal)
                {
                    pos--;
                    sys_write("\b");
                }
            }
        }
        else    // Printable characters
        {
            if (pos >= CMD_MAXLEN)
            {
                printf("\nCommand buffer full!\n");
                printf("<root@UCAS_OS> # ");
                printf(cmd_buf);
                continue;
            }
            if (ch == '\\' && !newline)
            {
                backslash_pos[unstore_backslash_num++] = pos;
                newline = 1;
            }
            else
            {
                newline = 0;
                cmd_buf[pos++] = (char)ch;
            }
            printf("%c", ch);
        }
    }
    return pos;
}

void printhelps()
{
    printf("Available commands:\n");
    printf("  exec <task_name> [args ...] : Execute a task with optional arguments.\n");
    printf("  exit                        : Exit the shell.\n");
    printf("  sleep <time(seconds)>       : Sleep for specified time in seconds.\n");
    printf("  kill <pid>                  : Kill the process with the given PID.\n");
    printf("  ps                          : Display the list of current processes.\n");
    printf("  getpid                      : Get the PID of the current process.\n");
    printf("  clear                       : Clear the shell screen.\n");
    printf("  tasks                       : List all available tasks.\n");
    printf("  help                        : Show this help message.\n");
}
