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
#include <stdint.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>
#include <stddef.h>
#include <stdlib.h>

#define SHELL_BEGIN 20
#define SHELL_INPUT_MAX 128
#define SHELL_WORD_MAX 16

static int parse_mask(const char *text,uint16_t *mask){
    uint32_t value=0;
    uint32_t base=10;

    if(!*text)return 0;
    if(text[0]=='0'&&(text[1]=='x'||text[1]=='X')){
        text+=2;
        base=16;
    }
    if(!*text)return 0;

    while(*text){
        uint32_t digit;
        if(*text>='0'&&*text<='9'){
            digit=(uint32_t)(*text-'0');
        }else if(base==16&&*text>='a'&&*text<='f'){
            digit=(uint32_t)(*text-'a'+10);
        }else if(base==16&&*text>='A'&&*text<='F'){
            digit=(uint32_t)(*text-'A'+10);
        }else{
            return 0;
        }

        if(digit>=base)return 0;
        value=value*base+digit;
        if(value>3)return 0;
        text++;
    }

    if(value==0)return 0;
    *mask=(uint16_t)value;
    return 1;
}

static int split_words(char *line, char *words[]){
    int count = 0;
    char *p = line;
    while (*p){
        while(*p==' '|| *p=='\t')p++;
        if(!*p)break;

        if(count == SHELL_WORD_MAX)return -1;

        words[count++]=p;
        while (*p && *p!=' ' && *p!='\t'){
            p++;\
        }
        if (*p){
            *p++ = '\0';
        }
    }

    words[count]=NULL;
    return count;
}

static int parse_pid(const char *text, pid_t *pid){
    uint32_t value = 0;
    if (!*text){
        return 0;
    }
    while (*text){
        if (*text<'0' || *text > '9')
            return 0;

        uint32_t digit=(uint32_t)(*text-'0');
        if (value>(2147483647u - digit)/10u)
            return 0;
        value=value*10u+digit;
        text++;
    }
    if (value == 0)
        return 0;
    *pid = (pid_t)value;
    return 1;
}

static int shell_set_vm_cfg(const char *policy, const char *freq_str)
{
    int fd = sys_open("/proc/sys/vm", O_RDWR);
    if (fd < 0) {
        printf("cache: cannot open /proc/sys/vm\n");
        return -1;
    }
    char cfg[128];
    strcpy(cfg, "page_cache_policy = ");
    strcat(cfg, policy);
    strcat(cfg, "\nwrite_back_freq = ");
    strcat(cfg, freq_str);
    strcat(cfg, "\n");
    int len = strlen(cfg);
    // Pad trailing spaces if shorter than previous config to avoid stale tail chars
    while (len < 64) {
        cfg[len++] = ' ';
    }
    cfg[len - 1] = '\n';
    cfg[len] = '\0';
    sys_lseek(fd, 0, SEEK_SET);
    int wr = sys_write(fd, cfg, len);
    sys_close(fd);
    if (wr != len) {
        printf("cache: write /proc/sys/vm failed\n");
        return -1;
    }
    return 0;
}

int main(void)
{
    sys_clear();
    sys_move_cursor(0, SHELL_BEGIN);
    printf("------------------- COMMAND -------------------\n");
    printf("> root@UCAS_OS: ");

    char line[SHELL_INPUT_MAX];
    int length=0;
    int previous_was_cr=0;

    while (1)
    {
        // TODO [P3-task1]: call syscall to read UART port
        int ch=sys_getchar();
        if (ch<=0){
            sys_yield();
            continue;
        }
        // TODO [P3-task1]: parse input
        // note: backspace maybe 8('\b') or 127(delete)
        if (ch =='\n'&& previous_was_cr){
            previous_was_cr=0;
            continue;
        }
        previous_was_cr=(ch=='\r');

        if (ch=='\b'||ch == 127){
            if(length > 0){
                length--;
                printf("\b");
            }
            continue;
        }

        if (ch!='\r' && ch!='\n'){
            if(ch>=32 && ch<=126 && length<SHELL_INPUT_MAX-1){
                line[length++] = (char)ch;
                printf("%c", ch);
            }
            continue;
        }

        line[length] ='\0';
        length=0;
        printf("\n");

        char *words[SHELL_WORD_MAX + 1];
        int count=split_words(line,words);

        // TODO [P3-task1]: ps, exec, kill, clear
        int prompt_drawn = 0;
        if(count<0){
            printf("Too many arguments.\n");
        }else if(count==0){
            // empty line
        }else if(strcmp(words[0], "ps")==0){
            if(count==1)
                sys_ps();
            else
                printf("Usage: ps\n");
        }else if (strcmp(words[0], "clear") == 0){
            if(count != 1){
                printf("Usage: clear\n");
            }else{
                sys_clear();
                sys_move_cursor(0, SHELL_BEGIN);
                printf("------------------- COMMAND -------------------\n");
                printf("> root@UCAS_OS: ");
                prompt_drawn = 1;
            }
        }else if(strcmp(words[0],"kill")==0){
            pid_t pid;
            if(count != 2 || !parse_pid(words[1],&pid)){
                printf("Usage: kill <pid>\n");
            }else if(sys_kill(pid)){
                printf("Killed process %d.\n", pid);
            }else{
                printf("Process %d not found or cannot be killed.\n", pid);
            }
        }else if (strcmp(words[0], "exec") == 0){
            int background=0;
            if(count>1 && strcmp(words[count - 1], "&") == 0){
                background=1;
                count--;
            }

            if(count<2){
                printf("Usage: exec <name> [args...] [&]\n");
            }else{
                words[count]=NULL;
                char **child_argv = &words[1];
                int child_argc = count-1;

                pid_t pid=sys_exec(child_argv[0], child_argc, child_argv);
                if (pid == 0){
                    printf("Cannot execute %s.\n", child_argv[0]);
                }else{
                    printf("Started %s, pid = %d.\n", child_argv[0], pid);
                    if (!background&&sys_waitpid(pid) == 0)
                        printf("Failed to wait for pid %d.\n", pid);
                }
            }
        }else if(strcmp(words[0],"taskset")==0){

            uint16_t mask;

            if(count>=3&&strcmp(words[1],"-p")!=0){
                if(!parse_mask(words[1],&mask)){
                    printf("Invalid mask. Use 0x1, 0x2, or 0x3.\n");
                }else{
                    char **task_argv=&words[2];
                    int task_argc=count-2;
                    int pid=sys_taskset(task_argv[0],task_argc,task_argv,mask);
                    if(pid==0){
                        printf("Cannot execute %s.\n",task_argv[0]);
                    }else{
                        printf("Started %s, pid = %d, mask = 0x%x.\n",task_argv[0],pid,mask);
                    }
                }
            }else if(count==4&&strcmp(words[1],"-p")==0){
                pid_t pid;
                if(!parse_mask(words[2],&mask)||!parse_pid(words[3],&pid)){
                    printf("Usage: taskset -p <mask> <pid>\n");
                }else if(sys_taskset_pid(pid,mask)){
                    printf("Updated pid %d mask to 0x%x.\n",pid,mask);
                }else{
                    printf("Process %d not found.\n",pid);
                }
            }else{
                printf("Usage: taskset <mask> <name> [args...] | taskset -p <mask> <pid>\n");
            }
                
            

        }else if(strcmp(words[0], "mkfs")==0){
            if(count != 1){
                printf("Usage: mkfs\n");
            }else if(sys_mkfs() != 0){
                printf("mkfs failed.\n");
            }
        }else if(strcmp(words[0], "statfs")==0){
            if(count != 1){
                printf("Usage: statfs\n");
            }else if(sys_statfs() != 0){
                printf("statfs failed.\n");
            }
        }else if(strcmp(words[0], "cd")==0){
            if(count == 1){
                if(sys_cd(NULL) != 0)
                    printf("cd failed.\n");
            }else if(count == 2){
                if(sys_cd(words[1]) != 0)
                    printf("cd: no such directory: %s\n", words[1]);
            }else{
                printf("Usage: cd [path]\n");
            }
        }else if(strcmp(words[0], "mkdir")==0){
            if(count != 2){
                printf("Usage: mkdir <path>\n");
            }else if(sys_mkdir(words[1]) != 0){
                printf("mkdir: cannot create directory '%s'\n", words[1]);
            }
        }else if(strcmp(words[0], "rmdir")==0){
            if(count != 2){
                printf("Usage: rmdir <path>\n");
            }else if(sys_rmdir(words[1]) != 0){
                printf("rmdir: failed to remove '%s'\n", words[1]);
            }
        }else if(strcmp(words[0], "ls")==0){
            int option = 0;
            char *path = NULL;
            if(count == 1){
                option = 0;
                path = NULL;
            }else if(count == 2){
                if(strcmp(words[1], "-l") == 0){
                    option = 1;
                }else{
                    path = words[1];
                }
            }else if(count == 3){
                if(strcmp(words[1], "-l") == 0){
                    option = 1;
                    path = words[2];
                }else if(strcmp(words[2], "-l") == 0){
                    option = 1;
                    path = words[1];
                }else{
                    printf("Usage: ls [-l] [path]\n");
                    option = -1;
                }
            }else{
                printf("Usage: ls [-l] [path]\n");
                option = -1;
            }
            if(option != -1 && sys_ls(path, option) != 0){
                printf("ls: cannot access '%s'\n", path ? path : ".");
            }
        }else if(strcmp(words[0], "touch")==0){
            if(count != 2){
                printf("Usage: touch <path>\n");
            }else if(sys_touch(words[1]) != 0){
                printf("touch: cannot create file '%s'\n", words[1]);
            }
        }else if(strcmp(words[0], "cat")==0){
            if(count != 2){
                printf("Usage: cat <path>\n");
            }else if(sys_cat(words[1]) != 0){
                printf("cat: cannot read file '%s'\n", words[1]);
            }
        }else if(strcmp(words[0], "ln")==0){
            if(count != 3){
                printf("Usage: ln <src> <dst>\n");
            }else if(sys_ln(words[1], words[2]) != 0){
                printf("ln: failed to link '%s' -> '%s'\n", words[1], words[2]);
            }
        }else if(strcmp(words[0], "rm")==0){
            if(count != 2){
                printf("Usage: rm <path>\n");
            }else if(sys_rm(words[1]) != 0){
                printf("rm: cannot remove '%s'\n", words[1]);
            }
        }else if(strcmp(words[0], "cache")==0){
            if(count == 1 || (count == 2 && strcmp(words[1], "status") == 0)){
                if(sys_cat("/proc/sys/vm") != 0)
                    printf("cache: cannot read /proc/sys/vm\n");
            }else if(count >= 2 && strcmp(words[1], "wb") == 0){
                const char *freq = (count == 3) ? words[2] : "30";
                if(shell_set_vm_cfg("write back", freq) == 0)
                    printf("Cache switched to write back (freq=%ss).\n", freq);
            }else if(count == 2 && strcmp(words[1], "wt") == 0){
                if(shell_set_vm_cfg("write through", "30") == 0)
                    printf("Cache switched to write through (dirty blocks flushed).\n");
            }else if(count == 2 && strcmp(words[1], "sync") == 0){
                sys_fs_sync(0);
                printf("Cache flushed and vm config reloaded.\n");
            }else if(count == 2 && strcmp(words[1], "on") == 0){
                sys_fs_sync(1);
                printf("FS cache enabled.\n");
            }else if(count == 2 && strcmp(words[1], "off") == 0){
                sys_fs_sync(2);
                printf("FS cache flushed and disabled.\n");
            }else if(count == 2 && strcmp(words[1], "clear") == 0){
                sys_fs_sync(3);
                printf("FS cache flushed and invalidated (cold).\n");
            }else{
                printf("Usage: cache [status|wb [freq]|wt|sync|on|off|clear]\n");
            }
        }else if(strcmp(words[0], "pwd")==0){
            if(count != 1){
                printf("Usage: pwd\n");
            }else{
                char cwd[256];
                if(sys_pwd(cwd, sizeof(cwd)) == 0){
                    printf("%s\n", cwd);
                }else{
                    printf("pwd failed.\n");
                }
            }
        }else if(strcmp(words[0], "mv")==0){
            if(count != 3){
                printf("Usage: mv <src> <dst>\n");
            }else if(sys_mv(words[1], words[2]) != 0){
                printf("mv: cannot move '%s' to '%s'\n", words[1], words[2]);
            }
        }else{
            printf("Unknown command: %s\n", words[0]);
        }

        if (!prompt_drawn)
            printf("> root@UCAS_OS: ");    
        /************************************************************/
        /* Do not touch this comment. Reserved for future projects. */
        /************************************************************/
    }

    return 0;
}
