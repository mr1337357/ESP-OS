#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_cache.h"

#include "os_thread.h"
#include "os_psram.h"
#include "os_elf.h"
#include "os_syscall.h"
#include "os_filedes.h"

SemaphoreHandle_t os_thread_mutex;

os_thread threads[OS_THREADS_MAX_THREADS];

struct thread_data
{
    void (*entry)(void *);
    void *arg;
};

struct exec_args
{
    int (*syscall)(int, void*);
    int argc;
    char **argv;
    char **envp;
};

void os_threads_init()
{
    int i,j;
    os_thread_mutex = xSemaphoreCreateMutex();
    memset(threads,0,sizeof(threads));
    for(i=0;i<OS_THREADS_MAX_THREADS;i++)
    {
        for(j=0;j<OS_THREADS_MAX_FILES;j++)
        {
            threads[i].filedes_list[j] = -1;
        }
        threads[i].close_sem = xSemaphoreCreateBinary();
    }
    threads[0].task = xTaskGetCurrentTaskHandle();
}

int os_threads_getpid()
{
    TaskHandle_t current = xTaskGetCurrentTaskHandle();
    int i;
    for(i=0;i<OS_THREADS_MAX_THREADS;i++)
    {
        if(threads[i].task == current)
        {
            return i;
        }
    }
    return -1; //we should probably force a crash here
}

os_thread *os_threads_get_current_thread()
{
    int pid = os_threads_getpid();
    if(pid > 0)
    {
        return &threads[pid];
    }
    return 0;
}

os_thread *os_threads_get_thread(int pid)
{
    if(pid > 0)
    {
        return &threads[pid];
    }
    return 0;
}

void _os_threads_launcher(void *arg)
{
    int fd;
    struct thread_data *thrd;
    struct thread_data thrd_local;
    //TaskHandle_t mytask;
    int pid = os_threads_getpid();
    thrd = arg;
    thrd_local = *thrd;
    free(thrd);
    thrd_local.entry(thrd_local.arg);
    //mytask = threads[pid].task;
    for(fd = 0; fd < OS_THREADS_MAX_FILES; fd++)
    {
        if(threads[pid].filedes_list[fd] >= 0)
        {
            os_file_close(threads[pid].filedes_list[fd]);
        }
        threads[pid].filedes_list[fd] = -1;
    }  
    os_psram_thread_free(pid);
    threads[pid].task = 0;
    xSemaphoreGive(threads[pid].close_sem);
    vTaskDelete(threads[pid].task);
}

void os_threads_copyfiles(int newpid, int oldpid)
{
    int i;
    for(i=0;i<OS_THREADS_MAX_FILES;i++)
    {
        if(threads[oldpid].filedes_list[i] >= 0)
        {
            threads[newpid].filedes_list[i] = threads[oldpid].filedes_list[i];
            os_file_claim(threads[newpid].filedes_list[i]);
        }
        else
        {
            threads[newpid].filedes_list[i] = -1;
        }
    }
}

int os_threads_create(void *entry,void *threadarg)
{
    struct thread_data *thrd;
    int oldpid;
    int i;
    for(i=0;i<OS_THREADS_MAX_THREADS;i++)
    {
        if(!threads[i].task)
        {
            break;
        }
    }
    if(i < OS_THREADS_MAX_THREADS)
    {
        thrd = heap_caps_malloc(sizeof(struct thread_data), MALLOC_CAP_SPIRAM);
        thrd->entry = entry;
        thrd->arg = threadarg;
        oldpid = os_threads_getpid();
        threads[i].code = threads[oldpid].code;
        threads[i].heap = threads[oldpid].heap;
        os_psram_duplicate_thread(oldpid,i);
        os_threads_copyfiles(i,oldpid);
        strcpy(threads[i].cwd,threads[oldpid].cwd);
        xTaskCreate(_os_threads_launcher, "app", 4096, thrd, tskIDLE_PRIORITY, &threads[i].task);
        return i;
    }
    return -1;
}

void Cache_WriteBack_All();

void os_threads_argv_copy(int argc, char **old_argv, char ***new_argv)
{
    int i;
    char **temp_argv;
    temp_argv = os_psram_code_malloc(sizeof(char *)*argc);
    for(i=0;i<argc;i++)
    {
        temp_argv[i] = os_psram_code_malloc(strlen(old_argv[i])+1);
        strcpy(temp_argv[i],old_argv[i]);
    }
    *new_argv = temp_argv;
}

void os_threads_envp_copy(char ***new_envp, char **old_envp)
{
    char **temp_envp;
    int count;
    int i;
    if(!old_envp)
    {
        *new_envp = 0;
        return;
    }
    count = 0;
    while(old_envp[count] != 0)
    {
        count++;
    }
    temp_envp = os_psram_code_malloc(sizeof(char *)*(count+1));
    for(i=0;i<count;i++)
    {
        temp_envp[i] = os_psram_code_malloc(strlen(old_envp[i])+1);
        strcpy(temp_envp[i],old_envp[i]);
    }
    temp_envp[count] = 0;
    *new_envp = temp_envp;
}

void os_threads_exec(char *filename, int argc, char **argv, char **envp)
{
    struct thread_data *thrd;
    struct exec_args *args;
    void *entry;
    int pid = os_threads_getpid();
    TaskHandle_t oldtask;
    oldtask = threads[pid].task;

    entry = (void *)elf_load(filename);
    if(entry == 0)
    {
        return;
    }
    thrd = heap_caps_malloc(sizeof(struct thread_data), MALLOC_CAP_SPIRAM);
    thrd->entry = entry;
    args = os_psram_code_malloc(sizeof(struct exec_args));
    args->syscall = syscall_handler;
    args->argc = argc;
    os_threads_argv_copy(argc,argv,&args->argv);
    os_threads_envp_copy(&args->envp, envp);
    thrd->arg = args;

    //unload memory
    os_psram_thread_free(pid);
    threads[pid].heap = threads[pid].code;
    threads[pid].code = 0;
    Cache_WriteBack_All();

    xTaskCreate(_os_threads_launcher, "app", 4096, thrd, tskIDLE_PRIORITY, &threads[pid].task);
    vTaskDelete(oldtask);
}

int os_threads_fd_usr2virt(int fd)
{
    os_thread *current = os_threads_get_current_thread();
    return current->filedes_list[fd];
}