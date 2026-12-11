idf_component_register(SRCS "src/os_elf.c" "src/os_psram.c" "src/os_thread.c" "src/os_vfs.c" "src/os_psram.c" "src/os_hal.c" "src/os_syscall.c" "src/os_filedes.c" "src/main.c" "src/os_devfs.c" "src/os_wifi.c" "src/os_socket.c"
                       INCLUDE_DIRS "inc"
                       REQUIRES esp_psram fatfs esp_driver_sdspi esp_mm esp_driver_i2c esp_timer esp_wifi
                       WHOLE_ARCHIVE)

set(image ../FATFS)

fatfs_create_spiflash_image(storage ${image} FLASH_IN_PROJECT PRESERVE_TIME)
