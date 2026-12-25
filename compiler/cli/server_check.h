#pragma once

#include <stdbool.h>

// `purr server-check <server> [--with <program>]`: starts the program beside a dedicated server that checks who joins, as
// the server starts it (platform/src/beside.h), and waits until it says it can check a player. The process's exit code.
int purr_server_check(int argc, char **argv);

// Takes away the check an older build of the server at `program` had beside it, so a new server never runs with it.
// False after saying what stayed.
bool server_check_clear(const char *program);
