#ifndef PURR_OWN_FILE_H
#define PURR_OWN_FILE_H

// Files of this process alone, as own_socket.h has sockets. Windows hands a program that starts every handle that may be
// inherited at that moment, and one of fopen's may be: a file open just then stays open for as long as that program runs,
// and is neither loaded, replaced nor removed meanwhile. The engine a game is inside of starts programs whenever it
// likes, `purr edits` for as long as a match. So every file here is opened with this after its mode:
//
//     fopen(path, "rb" PURR_OWN_FILE)
//
// Elsewhere an open file is in nobody's way (purr/internal/held_file.h), and it is nothing.
#ifdef _WIN32
#define PURR_OWN_FILE "N"
#define PURR_OWN_FILE_WIDE L"N"
#else
#define PURR_OWN_FILE ""
#endif

#endif
