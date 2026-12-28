#pragma once
#include <sys/socket.h>
#include <sys/select.h>
#include <unistd.h>
#include <fcntl.h>
int pc_socket(int, int, int);
int pc_bind(int, const struct sockaddr *, socklen_t);
int pc_connect(int, const struct sockaddr *, socklen_t);
int pc_fcntl(int, int, ...);
int pc_getsockopt(int, int, int, void *, socklen_t *);
int pc_select(int, fd_set *, fd_set *, fd_set *, struct timeval *);
ssize_t pc_send(int, const void *, size_t, int);
ssize_t pc_recv(int, void *, size_t, int);
int pc_shutdown(int, int);
int pc_close(int);
#define socket pc_socket
#define bind pc_bind
#define connect pc_connect
#define fcntl pc_fcntl
#define getsockopt pc_getsockopt
#define select pc_select
#define send pc_send
#define recv pc_recv
#define shutdown pc_shutdown
#define close pc_close
