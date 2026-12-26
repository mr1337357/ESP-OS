#include <stdio.h>
#include <dirent.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "os_psram.h"
#include "os_hal.h"
#include "os_vfs.h"
#include "os_thread.h"
#include "os_filedes.h"
#include "os_wifi.h"

void init_launcher(void *arg)
{
    int fd;
    os_thread *current = os_threads_get_current_thread();
    fd = os_file_adopt(stdin);
    current->filedes_list[0] = fd;
    fd = os_file_adopt(stdout);
    current->filedes_list[1] = fd;
    current->filedes_list[2] = fd;
    strcpy(current->cwd,"/");
    os_threads_exec("/sdcard/espos/bin/init", 0, 0, 0);
    printf("SD Init not found\r\n");
    os_threads_exec("/internal/espos/bin/init", 0, 0, 0);
    printf("PANIC: init not found\r\n");
}

void app_main(void)
{
    //esp_err_t ret;
    vTaskDelay(1000 / portTICK_PERIOD_MS);
    printf("os start\n");
    os_psram_init();
    os_hal_spi_init();
    os_hal_i2c_init();
    os_vfs_init();
    os_threads_init();
    os_threads_create(init_launcher, 0);
    while(1)
    {
        vTaskDelay(1000 / portTICK_PERIOD_MS);
    }

}
