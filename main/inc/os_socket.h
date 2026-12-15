#include <sys/socket.h>

int os_socket(int domain, int type, int protocol);

int os_setsockopt(int socket, int level, int option_name, const void *option_value, socklen_t option_len);

int os_getsockopt(int socket, int level, int option_name, const void *option_value, socklen_t *option_len);

int os_connect(int socket, const struct sockaddr *address, socklen_t address_len);
