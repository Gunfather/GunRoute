// GunRoute - plataforma (Windows / Linux / macOS)
#pragma once
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef SOCKET socket_t;
#define SOCK_INVALID INVALID_SOCKET
inline void SockClose(socket_t& s) {
    if (s != INVALID_SOCKET) {
        closesocket(s);
        s = INVALID_SOCKET;
    }
}
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <poll.h>
#include <limits.h>
#include <cstdlib>
#include <cstring>
typedef int socket_t;
#define SOCK_INVALID (-1)
inline void SockClose(socket_t& s) {
    if (s >= 0) {
        ::close(s);
        s = -1;
    }
}
#ifndef SD_BOTH
#define SD_BOTH SHUT_RDWR
#endif
#ifndef SD_SEND
#define SD_SEND SHUT_WR
#endif
#endif
