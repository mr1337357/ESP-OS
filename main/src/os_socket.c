#include <sys/socket.h>

#include "os_filedes.h"

int os_socket(int domain, int type, int protocol)
{
    int vfd;
    int sfd = socket(domain, type, protocol);
    if(sfd < 0)
    {
        return sfd;
    }
    //swap out ESP file descriptor for OS file descriptor
    vfd = os_file_fadopt(sfd); 
    if(vfd < 0)
    {
        close(sfd);
        return vfd;
    }
    return vfd;
}

int os_setsockopt(int socket, int level, int option_name, const void *option_value, socklen_t option_len)
{
    int realfd = os_file_virt2phys(socket);
    if(realfd < 0)
    {
        return -1;
    }
    return setsockopt(realfd, level, option_name, option_value, option_len);
}

int os_getsockopt(int socket, int level, int option_name, const void *option_value, socklen_t *option_len)
{
    int realfd = os_file_virt2phys(socket);
    if(realfd < 0)
    {
        return -1;
    }
    return getsockopt(realfd, level, option_name, option_value, option_len);
}

int os_connect(int socket, const struct sockaddr *address, socklen_t address_len)
{
    int realfd = os_file_virt2phys(socket);
    if(realfd < 0)
    {
        return -1;
    }
    return connect(realfd, address, address_len);
}

