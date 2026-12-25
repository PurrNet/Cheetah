#pragma once

#include <stdbool.h>

#include "purr/gate.h"

// The program beside a dedicated server that checks who its players are (purr/serve.h, --authenticator): the game's
// own check, in the language it was written in, which the server has none of. Started with the server, asked on its
// standard input a line a proof, answering on its standard output:
//
//   check <id> <the proof, base64>
//   purr-auth accept <id> <the account, base64>
//   purr-auth deny <id> <what the player reads, UTF-8 in base64>
//   purr-auth fail <id> <nothing: a check that broke, for which the server has words>
//   purr-auth ready
//
// `ready` is once, before any answer: it can check a player from now on, which `purr server-check` waits for where the
// server is built (beside.h). Anything else it prints is the server's output. It ends as its input does. One that ends
// before is started again, waiting longer each time; a player who joins meanwhile is denied, never let in.

typedef struct authenticator authenticator;

// Runs `command`: a program and its arguments, with double quotes around one that has spaces. Or, with none, what
// the file `beside` says: one on each line, in that file's folder, where a program that starts with `./` is. NULL
// after saying on stderr what's wrong.
authenticator *authenticator_start(const char *command, const char *beside);
// Once a turn of the server's, after the gate's update: its proofs to the program, and the answers back.
void authenticator_update(authenticator *a, purr_gate *gate, double now);
void authenticator_stop(authenticator *a);
