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
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SHELL_BEGIN 20
#define CMD_MAXLEN 60 // max length of a command
#define MAXCMDNUM 32  // max number of commands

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
    CMKFS,
    CSTATFS,
    CCD,
    CMKDIR,
    CRMDIR,
    CLS,
    CTOUCH,
    CCAT,
    CLN,
    CRM,
    INVALID
}; //define commands
typedef enum COMMANDS cmd_t;

// 后续可添加调用表实现方法
typedef long (*shell_cmd_t)(int argc, char **argv); // 以int argc, char** argv为参数，返回long的函数指针类型
shell_cmd_t shellcmds[MAXCMDNUM];

char cwd_path[128] = "/"; // current working directory

void init_funcs(void);
cmd_t parse_cmd(char *cmdstr, int *argc, char **argv); // 原地分隔字符串
int parse_input(char *cmd_buf, int *nowterminal);

void sh_exec(int argc, char **argv);
void sh_exit(void);
void sh_sleep(int argc, char **argv);
void sh_kill(int argc, char **argv);
void sh_pid(void);
void sh_clear(void);
void printhelps(void);
void sh_mkfs(void);
void sh_statfs(void);
void sh_cd(int argc, char **argv);
void sh_mkdir(int argc, char **argv);
void sh_rmdir(int argc, char **argv);
void sh_ls(int argc, char **argv);
void sh_touch(int argc, char **argv);
void sh_cat(int argc, char **argv);
void sh_ln(int argc, char **argv);
void sh_rm(int argc, char **argv);

int main(void) {
    init_funcs();
    sys_move_cursor(0, SHELL_BEGIN);
    printf("------------------- COMMAND -------------------\n");
    int cmd_pos              = 0;
    char cmd_buf[CMD_MAXLEN] = "\0";

    int nowterminal = 0;

    int argc = 0;
    char *argv[16]; // max 10 arguments
    while (1) {
        printf("<root@UCAS_OS> ");
        printf("%s", cwd_path);
        printf("# ");
        nowterminal = 0;
        // TODO [P3-task1]: call syscall to read UART port
        cmd_pos = parse_input(cmd_buf, &nowterminal);
        if (cmd_pos == 0)
            continue;

        // TODO [P3-task1]: parse input
        // note: backspace maybe 8('\b') or 127(delete)
        cmd_t type = parse_cmd(cmd_buf, &argc, argv);
        // TODO [P3-task1]: ps, exec, kill, clear

        /************************************************************/
        // TODO [P6-task1]: mkfs, statfs, cd, mkdir, rmdir, ls

        // TODO [P6-task2]: touch, cat, ln, ls -l, rm
        /************************************************************/
        if (type != INVALID && shellcmds[type] != NULL)
            shellcmds[type](argc, argv);
        else if (type != INVALID && shellcmds[type] == NULL)
            printf("[ERROR] Command not implemented yet.\n");
        else
            ; // do nothing for invalid command
        cmd_pos = 0;
    }
    return 0;
}

cmd_t parse_cmd(char *cmdstr, int *argc, char **argv) {
    int i   = 0;
    char *p = cmdstr;
    // 分隔字符串
    while (*p != '\0') {
        while (isspace(*p))
            p++; // skip spaces
        if (*p == '\0')
            break;
        argv[i++] = p; // record the beginning of a word
        while (*p != '\0' && !isspace(*p))
            p++; // move to the end of the word
        if (*p != '\0')
            *p++ = '\0'; // replace space with null terminator
    }
    *argc = i;
    // identify command
    if (strcmp(argv[0], "exec") == 0)
        return CEXEC;
    else if (strcmp(argv[0], "exit") == 0)
        return CEXIT;
    else if (strcmp(argv[0], "sleep") == 0)
        return CSLEEP;
    else if (strcmp(argv[0], "kill") == 0)
        return CKILL;
    else if (strcmp(argv[0], "ps") == 0)
        return CPS;
    else if (strcmp(argv[0], "getpid") == 0)
        return CGETPID;
    else if (strcmp(argv[0], "clear") == 0)
        return CCLEAR;
    else if (strcmp(argv[0], "tasks") == 0)
        return CTASKS;
    else if (strcmp(argv[0], "help") == 0)
        return CHELP;
    else if (strcmp(argv[0], "mkfs") == 0)
        return CMKFS;
    else if (strcmp(argv[0], "statfs") == 0)
        return CSTATFS;
    else if (strcmp(argv[0], "cd") == 0)
        return CCD;
    else if (strcmp(argv[0], "mkdir") == 0)
        return CMKDIR;
    else if (strcmp(argv[0], "rmdir") == 0)
        return CRMDIR;
    else if (strcmp(argv[0], "ls") == 0)
        return CLS;
    else if (strcmp(argv[0], "touch") == 0)
        return CTOUCH;
    else if (strcmp(argv[0], "cat") == 0)
        return CCAT;
    else if (strcmp(argv[0], "ln") == 0)
        return CLN;
    else if (strcmp(argv[0], "rm") == 0)
        return CRM;
    else {
        printf("Invalid command: %s\n", cmdstr);
        return INVALID;
    }
}

void init_funcs(void) {
    shellcmds[CEXEC]   = (shell_cmd_t)sh_exec;
    shellcmds[CEXIT]   = (shell_cmd_t)sh_exit;
    shellcmds[CSLEEP]  = (shell_cmd_t)sh_sleep;
    shellcmds[CKILL]   = (shell_cmd_t)sh_kill;
    shellcmds[CPS]     = (shell_cmd_t)sys_ps;
    shellcmds[CGETPID] = (shell_cmd_t)sh_pid;
    shellcmds[CCLEAR]  = (shell_cmd_t)sh_clear;
    shellcmds[CTASKS]  = (shell_cmd_t)sys_tasks;
    shellcmds[CHELP]   = (shell_cmd_t)printhelps;
    shellcmds[CMKFS]   = (shell_cmd_t)sh_mkfs;
    shellcmds[CSTATFS] = (shell_cmd_t)sh_statfs;
    shellcmds[CCD]     = (shell_cmd_t)sh_cd;
    shellcmds[CMKDIR]  = (shell_cmd_t)sh_mkdir;
    shellcmds[CRMDIR]  = (shell_cmd_t)sh_rmdir;
    shellcmds[CLS]     = (shell_cmd_t)sh_ls;
    shellcmds[CTOUCH]  = (shell_cmd_t)sh_touch;
    shellcmds[CCAT]    = (shell_cmd_t)sh_cat;
    shellcmds[CLN]     = (shell_cmd_t)sh_ln;
    shellcmds[CRM]     = (shell_cmd_t)sh_rm;
}

int parse_input(char *cmd_buf, int *nowterminal) {
    int ch;
    int pos                            = 0;
    int newline                        = 0;
    int unstore_backslash_num          = 0;
    int backslash_pos[CMD_MAXLEN >> 1] = {-1};
    while ((ch = sys_getchar())) {
        if (ch == -1)
            continue;
        if (ch < 32 || ch == 127) { // Control characters
            if (ch == '\n' || ch == '\r') {
                if (newline) { // previous char is '\'
                    newline               = 0;
                    unstore_backslash_num = 0; // 换行就无法删除了
                    backslash_pos[0]      = -1;
                    printf("\n> ");
                    *nowterminal = pos;
                    continue;
                }
                cmd_buf[pos] = '\0';
                printf("\n");
                break;
            } else if (ch == 27) { // Escape or VT100 sequences
                while ((ch = sys_getchar())) {
                    if (ch == -1)
                        continue;
                    if (ch == '[') {
                        while ((ch = sys_getchar())) {
                            if (ch == -1)
                                continue;
                            break;
                        }
                        break;
                    }
                    break;
                }
                pos        = 0;
                cmd_buf[0] = '\0';
                printf("\n^[Escape] Cancelled\n");
                break;
            } else if (ch == 127 || ch == '\b') { // Backspace
                if (unstore_backslash_num != 0) {
                    if (pos == backslash_pos[unstore_backslash_num - 1] + 1) {
                        newline = 1;
                        pos--;
                        sys_screen_write("\b"); // 删除掉未保存的 '\'
                        continue;
                    } else if (pos == backslash_pos[unstore_backslash_num - 1]) {
                        unstore_backslash_num--;
                        newline = 0;
                        sys_screen_write("\b"); // 删除掉未保存的 '\'
                        continue;
                    }
                }
                // 没有未保存的 '\'
                if (pos > *nowterminal) {
                    pos--;
                    sys_screen_write("\b");
                }
            }
        } else { // Printable characters
            if (pos >= CMD_MAXLEN) {
                printf("\nCommand buffer full!\n");
                printf("<root@UCAS_OS> # ");
                printf(cmd_buf);
                continue;
            }
            if (ch == '\\' && !newline) {
                backslash_pos[unstore_backslash_num++] = pos;
                newline                                = 1;
            } else {
                newline        = 0;
                cmd_buf[pos++] = (char)ch;
            }
            printf("%c", ch);
        }
    }
    return pos;
}

void sh_exec(int argc, char **argv) {
    if (argc < 2) {
        printf("Usage: exec <task_name> [args ...]\n");
        return;
    }
    pid_t pid = sys_exec(argv[1], argc - 1, argv + 1);
    int bg    = (argc > 0 && argv[argc - 1][0] == '&' && argv[argc - 1][1] == '\0') ? 1 : 0; // whether run in background
    int err   = 0;
    if (pid) {
        printf("Info: execute %s successfully, pid = %d ...\n", argv[1], pid);
    } else {
        printf("Error: execute %s failed!\n", argv[1]);
        err = 1;
    }
    if (!bg && !err) {
        printf("task %s keep running, waiting for it to finish...\n", argv[1]);
        sys_waitpid(pid);
    }
}

void sh_exit(void) {
    printf("Exit is not supported in shell now!\n");
}

void sh_sleep(int argc, char **argv) {
    if (argc != 2) {
        printf("Usage: sleep <time(seconds)>\n");
        return;
    }
    sys_sleep(atoi(argv[1]));
    printf("Wake up from sleep %s seconds.\n", argv[1]);
}

void sh_kill(int argc, char **argv) {
    if (argc != 2) {
        printf("Usage: kill <pid>\n");
        return;
    }
    int pid = atoi(argv[1]);
    if (pid == 1 || pid == 0) {
        printf("Error: cannot kill pid %d!\n", pid);
        return;
    }
    if (sys_kill(pid)) {
        printf("Info: kill %d successfully.\n", pid);
    } else {
        printf("Error: kill %d failed!\n", pid);
    }
}

void sh_pid(void) {
    pid_t pid = sys_getpid();
    printf("Current PID: %d\n", pid);
}

void sh_clear(void) {
    sys_clear();
    sys_move_cursor(0, SHELL_BEGIN);
    printf("------------------- COMMAND -------------------\n");
}

void printhelps() {
    printf("Available commands:\n");
    printf("  exec <task> [args ...] : Execute a task with optional arguments.\n");
    printf("  exit                   : Exit the shell.\n");
    printf("  sleep <time(s)>        : Sleep for specified time in seconds.\n");
    printf("  kill <pid>             : Kill the process with the given PID.\n");
    printf("  ps                     : Display the list of current processes.\n");
    printf("  getpid                 : Get the PID of the current process.\n");
    printf("  clear                  : Clear the shell screen.\n");
    printf("  tasks                  : List all available tasks.\n");
    printf("  help                   : Show this help message.\n");
    printf("  mkfs                   : Create a new file system.\n");
    printf("  statfs                 : Display file system status.\n");
    printf("  cd <path>              : Change the current directory.\n");
    printf("  mkdir <path>           : Create a new directory.\n");
    printf("  rmdir <path>           : Remove a directory.\n");
    printf("  ls [-l]                : List directory contents.\n");
    printf("  touch <path>           : Create a new file or update its timestamp.\n");
    printf("  cat <path>             : Display file contents.\n");
    printf("  ln <src> <dst>         : Create a hard link to a file.\n");
    printf("  rm <path>              : Remove a file.\n");
}

void sh_mkfs(void) {
    sys_mkfs();
}

void sh_statfs(void) {
    sys_statfs();
}

void sh_cd(int argc, char **argv) {
    if (argc != 2) {
        printf("Usage: cd <path>\n");
        return;
    }
    if (sys_cd(argv[1]) == 0) {
        // TODO [P6-task1]: change cwd_path
        printf("[Info] changed directory to %s successfully.\n", argv[1]);
        strcpy(cwd_path, argv[1]);
    } else {
        printf("[ERROR] Failed to change directory to %s.\n", argv[1]);
    }
}

void sh_mkdir(int argc, char **argv) {
    if (argc != 2) {
        printf("Usage: mkdir <path>\n");
        return;
    }
    if (sys_mkdir(argv[1]) == 0) {
        printf("[Info] directory %s created successfully.\n", argv[1]);
    } else {
        printf("[ERROR] Failed to create directory %s.\n", argv[1]);
    }
}

void sh_rmdir(int argc, char **argv) {
    if (argc != 2) {
        printf("Usage: rmdir <path>\n");
        return;
    }
    if (sys_rmdir(argv[1]) == 0) {
        printf("[Info] directory %s removed successfully.\n", argv[1]);
    } else {
        printf("[ERROR] Failed to remove directory %s.\n", argv[1]);
    }
}

void sh_ls(int argc, char **argv) {
    int option = 0; // default option
    if (argc == 2 && strcmp(argv[1], "-l") == 0) {
        option = 1; // long listing format
    } else if (argc > 2) {
        printf("Usage: ls [-l]\n");
        return;
    }
    if (sys_ls(".", option)) // list current directory
        printf("[ERROR] ls command failed.\n");
}

void sh_touch(int argc, char **argv) {
    if (argc != 2) {
        printf("Usage: touch <path>\n");
        return;
    }
    // TODO [P6-task2]: Implement touch functionality
    if (sys_touch(argv[1]) == 0) {
        printf("[Info] file %s touched successfully.\n", argv[1]);
    } else {
        printf("[ERROR] Failed to touch file %s.\n", argv[1]);
    }
}

void sh_cat(int argc, char **argv) {
    if (argc != 2) {
        printf("Usage: cat <path>\n");
        return;
    }
    // TODO [P6-task2]: Implement cat functionality
    if (sys_cat(argv[1])) {
        printf("[ERROR] Failed to cat file %s.\n", argv[1]);
    }
}

void sh_ln(int argc, char **argv) {
    if (argc != 3) {
        printf("Usage: ln <src_path> <dst_path>\n");
        return;
    }
    // TODO [P6-task2]: Implement ln functionality
    if (sys_ln(argv[1], argv[2]) == 0) {
        printf("[Info] link from %s to %s created successfully.\n", argv[1], argv[2]);
    } else {
        printf("[ERROR] Failed to create link from %s to %s.\n", argv[1], argv[2]);
    }
}

void sh_rm(int argc, char **argv) {
    if (argc != 2) {
        printf("Usage: rm <path>\n");
        return;
    }
    // TODO [P6-task2]: Implement rm functionality
    if (sys_rm(argv[1]) == 0) {
        printf("[Info] file %s removed successfully.\n", argv[1]);
    } else {
        printf("[ERROR] Failed to remove file %s.\n", argv[1]);
    }
}
