#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/select.h>
#include <sys/stat.h>
#include "esp_timer.h"

#include "os_syscall.h"
#include "os_thread.h"
#include "os_filedes.h"
#include "os_psram.h"
#include "os_socket.h"

typedef struct
{
    int fd;
    int len;
    uint8_t *buffer;
} fileop;

typedef struct 
{
    void *entry;
    void *threadarg;
} clone_args;

typedef struct
{
    char *fname;
    char **argv;
    char **env;
} exec_args; //lol we just un-consted their memory

typedef struct
{
    int pid;
    int *status;
    int options;
} waitpid_args;

typedef struct
{
    char *buffer;
    int length;
} getcwd_args;

typedef struct
{
    void **retp;
    int len;
}   malloc_args;

typedef struct
{
    int fd;
    struct dirent *de;
} readdir_args;

typedef struct
{
    int oldfd;
    int newfd;
} dup2_args;

typedef struct
{
    int fd;
    int cmd;
    va_list args;
} ioctl_args;

typedef struct
{
    int nfds;
    fd_set *readfds;
    fd_set *writefds;
    fd_set *exceptfds;
    struct timeval *timeout;
} select_args;

typedef struct
{
    int domain;
    int type;
    int protocol;
} socket_args;

typedef struct
{
    int fd;
    int level;
    int option_name;
    void *option_value;
    socklen_t *option_len;
} sockopt_args;

typedef struct
{
    int fd;
    struct sockaddr *address;
    socklen_t address_len;
} connect_args;

int syscall_file_read(fileop *fop)
{
    os_thread *current = os_threads_get_current_thread();
    if(fop->fd < 0 || fop->fd >= OS_THREADS_MAX_FILES)
    {
        return -1;
    }
    if(current->filedes_list[fop->fd] < 0)
    {
        return -1;
    }
    return os_file_read(current->filedes_list[fop->fd],fop->buffer,fop->len);
}

int syscall_file_write(fileop *fop)
{
    os_thread *current = os_threads_get_current_thread();
    if(fop->fd < 0 || fop->fd >= OS_THREADS_MAX_FILES)
    {
        return -1;
    }
    if(current->filedes_list[fop->fd] < 0)
    {
        return -1;
    }
    return os_file_write(current->filedes_list[fop->fd],fop->buffer,fop->len);
}

int syscall_file_open(fileop *fop)
{
    os_thread *current = os_threads_get_current_thread();
    int fd;
    for(fd = 0; fd < OS_THREADS_MAX_FILES; fd++)
    {
        if(current->filedes_list[fd] < 0)
        {
            break;
        }
    }
    if(fd == OS_THREADS_MAX_FILES)
    {
        return -1;
    }
    char *abspath = os_file_rel2abs(current->cwd,(char *)fop->buffer);
    current->filedes_list[fd] = os_file_open((char *)abspath,fop->fd);
    if(current->filedes_list[fd] < 0)
    {
        return -1;
    }
    return fd;
}

int syscall_file_close(fileop *fop)
{
    int tempfd = fop->fd;
    os_thread *current = os_threads_get_current_thread();
    if(tempfd < 0 || tempfd >= OS_THREADS_MAX_FILES)
    {
        return -1;
    }
    if(current->filedes_list[tempfd] < 0)
    {
        return -1;
    }
    tempfd = current->filedes_list[tempfd];
    current->filedes_list[fop->fd] = -1;
    return os_file_close(tempfd);
}

int syscall_readdir(readdir_args *args)
{
    os_thread *current = os_threads_get_current_thread();
    return os_file_readdir(current->filedes_list[args->fd], args->de);
}

int syscall_clone(clone_args *args)
{
    return os_threads_create(args->entry,args->threadarg);
}

int syscall_exec(exec_args *args)
{
    int argc;
    if(args == 0 || args->argv == 0)
    {
        return -1;
    }
    for(argc = 0; args->argv[argc] != 0; argc++)
    {
    }
    os_threads_exec(args->fname, argc, args->argv, args->env);
    return -1;
}

int syscall_waitpid(waitpid_args *args)
{
    if(args->pid < 1)
    {
        return -1;
    }
    //ignore status and flags for now
    xSemaphoreTake(os_threads_get_thread(args->pid)->close_sem, portMAX_DELAY);
    return args->pid;
}

int syscall_chdir(char *args)
{
    char *newpath;
    os_thread *current = os_threads_get_current_thread();
    if(!args)
    {
        return -1;
    }
    //printf("chdir current %s request %s\n",current->cwd,args);
    newpath = os_file_rel2abs(current->cwd, args);
    //printf("newpath %s\n",newpath);
    if(newpath)
    {
        DIR *testdir = opendir(newpath);
        if(testdir == 0)
        {
            //printf("testfd failed\n");
            return -1;
        }
        closedir(testdir);
        strcpy(current->cwd,newpath);
        return 0;
    }
    return -1;
}

int syscall_getcwd(getcwd_args *args)
{
    os_thread *current = os_threads_get_current_thread();
    strncpy(args->buffer,current->cwd,args->length);
    return 0;
}

int syscall_malloc(malloc_args *args)
{
    *args->retp = os_psram_heap_malloc(args->len);
    return 0;
}

int syscall_free(void *ptr)
{
    os_psram_free(ptr);
    return 0;
}

int syscall_dup2(dup2_args *args)
{
    os_thread *current = os_threads_get_current_thread();
    if(args->oldfd < 0 || args->oldfd >= OS_THREADS_MAX_FILES)
    {
        return -1;
    }
    if(args->newfd >= OS_THREADS_MAX_FILES)
    {
        return -1;
    }
    if(args->newfd < 0)
    {
        for(args->newfd = 0; args->newfd < OS_THREADS_MAX_FILES; args->newfd++)
        {
            if(current->filedes_list[args->newfd] < 0)
            {
                break;
            }
        }
        if(args->newfd == OS_THREADS_MAX_FILES)
        {
            return -1;
        }
    }
    os_file_close(current->filedes_list[args->newfd]);
    os_file_claim(current->filedes_list[args->oldfd]);
    current->filedes_list[args->newfd] = current->filedes_list[args->oldfd];
    return args->newfd;
}

int syscall_ioctl(ioctl_args *args)
{
    os_thread *current = os_threads_get_current_thread();
    if(args->fd < 0 || args->fd >= OS_THREADS_MAX_FILES)
    {
        return -1;
    }
    if(current->filedes_list[args->fd] < 0)
    {
        return -1;
    }
    return os_file_ioctl(current->filedes_list[args->fd],args->cmd,args->args);
}

int syscall_nanosleep(struct timespec *ts)
{
    //if as long as a millisecond then just let the os do other stuff
    if(ts->tv_sec > 0 || ts->tv_nsec > 1000000)
    {
        int ms = ts->tv_sec * 1000;
        ms += ts->tv_nsec / 1000000;
        vTaskDelay(pdMS_TO_TICKS(ms));
    }
    else//if less then spinlock the thread
    {
        int us = ts->tv_nsec / 1000;
        uint64_t end = esp_timer_get_time() + us;
        while(end > esp_timer_get_time());
    }
    return 0;
}

int syscall_gettimeofday(struct timeval *tv)
{
    return gettimeofday(tv,0);
}

int syscall_settimeofday(struct timeval *tv)
{
    return settimeofday(tv,0);
}

int syscall_select(select_args *sa)
{
    os_thread *current = os_threads_get_current_thread();
    int i;
    int nfds = 0;
    int rv;
    int virt;
    int phys;
    fd_set readfds;
    fd_set writefds;
    fd_set exceptfds;
    FD_ZERO(&readfds);
    FD_ZERO(&writefds);
    FD_ZERO(&exceptfds);
    //translate application file descriptors to kernel file descriptors
    for(i=0;i<sa->nfds;i++)
    {
        if(current->filedes_list[i] < 0)
        {
            continue;
        }
        virt = current->filedes_list[i];
        phys = os_file_virt2phys(virt);
        if(nfds < phys)
        {
            nfds = phys;
        }
        if(FD_ISSET(i,sa->readfds))
        {
            FD_SET(phys,&readfds);
        }
        if(FD_ISSET(i,sa->writefds))
        {
            FD_SET(phys,&writefds);
        }
        if(FD_ISSET(i,sa->exceptfds))
        {
            FD_SET(phys,&exceptfds);
        }
    }
    rv = select(nfds+1, &readfds, &writefds, &exceptfds, sa->timeout);
    if(rv < 1)
    {
        return rv;
    }
    for(i=0;i<sa->nfds;i++)
    {
        virt = current->filedes_list[i];
        phys = os_file_virt2phys(virt);
        if(FD_ISSET(i,sa->readfds))
        {
            if(!FD_ISSET(phys,&readfds))
            {
                FD_CLR(i,sa->readfds);
            }
        }
        if(FD_ISSET(i,sa->writefds))
        {
            if(!FD_ISSET(phys,&writefds))
            {
                FD_CLR(i,sa->writefds);
            }
        }
        if(FD_ISSET(i,sa->exceptfds))
        {
            if(!FD_ISSET(phys,&exceptfds))
            {
                FD_CLR(i,sa->exceptfds);
            }
        }
    }
    return rv;
}

int syscall_mkdir(char *path)
{
    os_thread *current = os_threads_get_current_thread();
    char *abspath = os_file_rel2abs(current->cwd,path);
    return mkdir(abspath,0777);
}

int syscall_socket(socket_args *sa)
{
    os_thread *current = os_threads_get_current_thread();
    int fd;
    for(fd = 0; fd < OS_THREADS_MAX_FILES; fd++)
    {
        if(current->filedes_list[fd] < 0)
        {
            break;
        }
    }
    if(fd == OS_THREADS_MAX_FILES)
    {
        return -1;
    }
    current->filedes_list[fd] = os_socket(sa->domain,sa->type,sa->protocol);
    if(current->filedes_list[fd] < 0)
    {
        return -1;
    }
    return fd;
}

int syscall_setsockopt(sockopt_args *sa)
{
    os_thread *current = os_threads_get_current_thread();
    if(current->filedes_list[sa->fd] < 0)
    {
        return -1;
    }
    return os_setsockopt(current->filedes_list[sa->fd], sa->level, sa->option_name, sa->option_value, *sa->option_len);
}

int syscall_getsockopt(sockopt_args *sa)
{
    os_thread *current = os_threads_get_current_thread();
    if(current->filedes_list[sa->fd] < 0)
    {
        return -1;
    }
    return os_getsockopt(current->filedes_list[sa->fd], sa->level, sa->option_name, sa->option_value, sa->option_len);
}

int syscall_connect(connect_args *ca)
{
    os_thread *current = os_threads_get_current_thread();
    if(current->filedes_list[ca->fd] < 0)
    {
        return -1;
    }
    return os_connect(current->filedes_list[ca->fd], ca->address, ca->address_len);
}


int syscall_handler(int syscall, void *args)
{
    //printf("syscall_handler(%d, %p)\r\n",syscall, args);
    switch(syscall)
    {
        case SYSCALL_READ:
            return syscall_file_read(args);
            break;
        case SYSCALL_WRITE:
            return syscall_file_write(args);
            break;
        case SYSCALL_OPEN:
            return syscall_file_open(args);
            break;
        case SYSCALL_CLOSE:
            return syscall_file_close(args);
            break;
        case SYSCALL_CLONE:
            return syscall_clone(args);
            break;
        case SYSCALL_EXEC:
            return syscall_exec(args);
            break;
        case SYSCALL_WAITPID:
            return syscall_waitpid(args);
            break;
        case SYSCALL_CHDIR:
            return syscall_chdir(args);
            break;
        case SYSCALL_GETCWD:
            return syscall_getcwd(args);
            break;
        case SYSCALL_MALLOC:
            return syscall_malloc(args);
            break;
        case SYSCALL_FREE:
            return syscall_free(args);
            break;
        case SYSCALL_READDIR:
            return syscall_readdir(args);
            break;
        case SYSCALL_DUP2:
            return syscall_dup2(args);
            break;
        case SYSCALL_IOCTL:
            return syscall_ioctl(args);
            break;
        case SYSCALL_NANOSLEEP:
            return syscall_nanosleep(args);
            break;
        case SYSCALL_GETTIMEOFDAY:
            return syscall_gettimeofday(args);
            break;
        case SYSCALL_SETTIMEOFDAY:
            return syscall_settimeofday(args);
            break;
        case SYSCALL_SELECT:
            return syscall_select(args);
            break;
        case SYSCALL_MKDIR:
            return syscall_mkdir(args);
            break;
        case SYSCALL_SOCKET:
            return syscall_socket(args);
            break;
        case SYSCALL_SETSOCKOPT:
            return syscall_setsockopt(args);
            break;
        case SYSCALL_GETSOCKOPT:
            return syscall_getsockopt(args);
            break;
        case SYSCALL_CONNECT:
            return syscall_connect(args);
            break;
    }
    return 0;
}
