#ifndef __OS_FILEDES_H__
#define __OS_FILEDES_H__

#include <stdio.h>
#include <dirent.h>

void filedes_init();

int os_file_virt2phys(int virt);

int os_file_adopt(FILE *adopted);

int os_file_fadopt(int newfd);

int os_file_open(char *filename, int mode);

int os_file_claim(int fd);

int os_file_close(int fd);

int os_file_read(int fd, void *buffer, int len);

int os_file_write(int fd, void *buffer, int len);

int os_file_readdir(int fd, struct dirent *dent);

int os_file_ioctl(int fd, int cmd, va_list args);

char *os_file_rel2abs(const char *base, char *filename);

#endif
