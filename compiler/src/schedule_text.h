// A game's schedule as the tools show it: in the developer's own names, each name and place a link to where it is
// written, and the hints of what a line costs its method. purrc prints it with its names and places marked
// (schedule_mark), and the marked text is made what a tool reads by the maps the front ends wrote beside their Purr
// (lines_map.h). It is made again from the same marks where only a map changed: a line added above a method moves its
// C# and leaves its Purr as it was, and nothing of the game is built.
#ifndef PURR_SCHEDULE_TEXT_H
#define PURR_SCHEDULE_TEXT_H

#include "common.h"

// While on, on this thread, what schedule_name and the like put is marked. The answer: whether it was on.
bool schedule_mark(bool on);
// `text` as the name of what is declared at `at`; where `at` is, "game.purr:28", which a host's file and line take the
// place of; and `text` as Purr to write, which is left out for a host whose developer writes none. Each puts its text
// alone where nothing is marked.
void schedule_put_name(sb *out, loc at, str text);
void schedule_put_place(sb *out, loc at);
void schedule_put_purr(sb *out, loc of, const char *text);
// "line 28", of a line in the file of the code that is said
void schedule_put_line(sb *out, loc at);
// Where the hints of the system `name` go, at the end of the line that names it. Nothing where nothing is marked.
void schedule_put_hints(sb *out, const char *name);

// What the marked text is of, put before it: the files its places are in, and what the hints go by. `kind` is what the
// stage line says of the system, "(per entity)"; `threads` what its own line says of its threads, "on one thread: it
// changes the singleton Score", or ""
void schedule_put_files(sb *facts);
void schedule_put_system(sb *facts, loc at, const char *name, const char *kind, const char *threads);
void schedule_put_view(sb *facts, loc at, const char *name);
// The system `name` is kept on one thread by what it changes of other entities' `type`, a declaration of the game's, at
// `at`: what an event sent there frees
void schedule_put_edit(sb *facts, const char *name, loc at, loc type_at, const char *type);
// The code `name`, declared at `code`, uses the reference `named` at `at`, and nothing on its path tested it
// (untested.h): the first use of it there, and what an editor's hint says of it
void schedule_put_untested(sb *facts, loc at, loc code, const char *name, const char *named, const char *hint);
// The two together, for schedule_made
void schedule_join(sb *out, const sb *facts, const sb *text);

// Of marked text (schedule_join): the schedule's plain text into `text`, and into `json` the file an editor reads.
// Either may be NULL. False for a text that is none, one of another purrc's.
bool schedule_made(const char *marked, sb *text, sb *json);

#endif
