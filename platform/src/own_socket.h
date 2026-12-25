#ifndef PURR_OWN_SOCKET_H
#define PURR_OWN_SOCKET_H

// Sockets of this process alone. A program it starts would otherwise be handed a copy of each (Windows gives it every
// handle that may be inherited, POSIX every descriptor), and a socket closes when its last copy does: the port stays
// taken and the other end never hears that this one left, for as long as that program runs. `purr edits` runs for as
// long as a match does. Every socket purr opens is opened here.

#include <stdint.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/socket.h>
#endif

// As socket(): INVALID_SOCKET or -1 for none, which are the same number here
static inline intptr_t purr_own_socket(const int family, const int type, const int protocol)
{
#ifdef _WIN32
    return (intptr_t)WSASocketW(family, type, protocol, NULL, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
#else
    const int s = socket(family, type, protocol);
    if (s >= 0) fcntl(s, F_SETFD, FD_CLOEXEC);
    return s;
#endif
}

// ...and as accept()
static inline intptr_t purr_own_accept(const intptr_t listener)
{
#ifdef _WIN32
    const SOCKET s = accept((SOCKET)listener, NULL, NULL);
    if (s != INVALID_SOCKET) SetHandleInformation((HANDLE)s, HANDLE_FLAG_INHERIT, 0);
    return (intptr_t)s;
#else
    const int s = accept((int)listener, NULL, NULL);
    if (s >= 0) fcntl(s, F_SETFD, FD_CLOEXEC);
    return s;
#endif
}

#endif
