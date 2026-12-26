# What games are built for, and where

<!-- targets: written by tools/targets.mjs -->
| A game for | CPU | built on | the oldest it runs on | `purr` option | dedicated server |
|---|---|---|---|---|---|
| Windows | x86-64 | Windows | Windows 10 | none | yes |
| Linux | x86-64 | any of the three | glibc 2.31 (Ubuntu 20.04, Debian 11) | `--linux` | yes |
| macOS | Apple silicon and Intel, in one file | macOS | macOS 12 | none | yes |
| Android | ARM64 | any of the three | Android 10 (API 29) | `--android` | no |
| Android | x86-64 | any of the three | Android 10 (API 29) | `--android` | no |
| iOS | ARM64 | any of the three | iOS 15 | `--ios` | no |
| Web | WebAssembly | any of the three | Chrome, Edge, Firefox and Safari with WebAssembly threads and SIMD | `--web` | no |

purr itself, which builds them, runs on Windows 10, glibc 2.31 (Ubuntu 20.04, Debian 11) and macOS 14 on Apple silicon, and newer.
<!-- /targets -->

A macOS game that ships (`--release`, `--distribution`, `--server`) is universal; one to try, without them, is for the
Mac that builds it. Games run on Intel Macs through the end of 2027; whether they do after that is decided then. purr
and the editors' side need Apple silicon.

The CPUs are the only ones: a player or an export for another CPU is refused before it is built, as one for a system
this machine doesn't build for is.

## What you write

The engine's own export, as ever. On the command line and for a server:

```
purr build --server --release --linux -o server/mygame-server
```

The list is `frontends/targets.json`. `node tools/targets.mjs` writes the table above and each engine's copy of it, by
which its package refuses the rest. A release is checked against it: `node tools/oldest_systems.mjs <folder>` reads what
each Linux and macOS program, library and object needs.
