# PurrNet Cheetah

A deterministic multiplayer simulation that lives beside a game engine instead of inside it: an ECS with server authority, prediction and rollback, written in the engine's own language and compiled to native code and WebAssembly.

You write your game's simulation in C#, GDScript, TypeScript or Unreal's C++ and Blueprints. Cheetah compiles it, runs it on many threads with bit-identical results on every machine, and keeps every player's match the same. Your engine still draws, plays sound and authors content.

## Install with a coding agent

An agent can't click through an editor, so each engine has steps made of file edits and commands. Read the engine's page
before installing:

- `https://purrnet.dev/api/mcp?engine=unity`
- `https://purrnet.dev/api/mcp?engine=godot`
- `https://purrnet.dev/api/mcp?engine=godot-csharp`
- `https://purrnet.dev/api/mcp?engine=three-js`
- `https://purrnet.dev/api/mcp?engine=unreal`

It needs no account. The address is also an [MCP server](https://purrnet.dev/docs/services/ai-assistants), for searching the docs.

## Get it

| Engine | Repository |
|---|---|
| Unity | [Cheetah-Unity](https://github.com/PurrNet/Cheetah-Unity) |
| Godot (GDScript and C#) | [Cheetah-Godot](https://github.com/PurrNet/Cheetah-Godot) |
| Unreal Engine | [Cheetah-Unreal](https://github.com/PurrNet/Cheetah-Unreal) |
| Three.js and the web | [Cheetah-Web](https://github.com/PurrNet/Cheetah-Web) |

This repository is the source of all four. The [latest release](https://github.com/PurrNet/Cheetah/releases/latest) also has sample Arena projects for Godot and Unreal.

Read the docs at [purrnet.dev/docs/cheetah](https://purrnet.dev/docs/cheetah). Cheetah is part of [PurrNet](https://purrnet.dev), which is free and open source.

## Build it

You need CMake 3.25+, Ninja, clang and Node 24. The C# front end also needs the .NET SDK, and the web tests need Chrome or Edge.

```sh
cmake --workflow --preset sanitize     # native, with AddressSanitizer
cmake --workflow --preset web-debug    # WebAssembly
```

Set `PURR_HIDDEN=1` first to keep the tests from opening windows or sound devices.

## What is where

| Folder | What it holds |
|---|---|
| `engine/` | The runtime: the ECS, the scheduler, networking, prediction and rollback |
| `platform/` | What differs between systems: threads, files, sockets, WebRTC, the web |
| `compiler/` | `purrc`, the compiler; `purr`, the command; the C# front end; the language server |
| `unity/`, `godot/`, `unreal/`, `web/` | Each engine's package and its tests |
| `packages/` | Physics (Box2D, Box3D), navigation, animation, vehicles and more |
| `docs/` | The guides for every engine |

## License

[MIT](LICENSE). Libraries included from others keep their own licenses, beside their code.
