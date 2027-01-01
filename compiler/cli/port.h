#pragma once

// `purr port`: a Unity project's MonoBehaviours or a web game's classes made simulated, each change shown before anything is written.
// argv is the command line as main has it, `port` at argv[1]. Returns the
// porter's exit code: 0 nothing to do, 1 failed, 2 usage, 3 ported clean, 4 ported with something left.
int purr_port(int argc, char **argv);
