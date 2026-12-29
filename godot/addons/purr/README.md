# PurrNet Cheetah for Godot

Your game's GDScript runs as a multiplayer match inside Godot. Every machine runs the same match, with the server in
charge, your own moves shown at once, and the world checked every tick. You write GDScript as you know it. A script is
part of the match when it extends `SimulatedIdentity` instead of `Node3D`, and a line above each function says when the
match runs it:

```gdscript
class_name Crate
extends SimulatedIdentity

var hp := 3

signal damaged(amount: int)


#@simulate
func _spin(delta: float) -> void:
	rotate_y(delta)


#@on(damaged)
func _hurt(amount: int) -> void:
	hp -= amount
```

[Every attribute](docs/scripts.md#attributes) is in the guide.

You need Godot 4.5 or newer.

**Docs**: [purrnet.dev/docs/cheetah](https://purrnet.dev/docs/cheetah)

## Start here

**[Your first game](docs/getting-started.md)**: install, two scripts, press Play, and play with someone. About ten
minutes.

**[All the guides](docs/index.md)**: a page for each thing you may need, from physics to dedicated servers.

**Godot .NET** · [C# setup](csharp/docs/getting-started.md) · [C# tests](csharp/docs/testing.md) · [C# guide](csharp/README.md)

## Install with a coding agent

The steps under Install are clicks in the Godot editor, which an agent can't do. The same install as file edits and
commands is at `https://purrnet.dev/api/mcp?engine=godot` (GDScript)
or `https://purrnet.dev/api/mcp?engine=godot-csharp` (C#). Read that page before installing.

It needs no account. The address is also an [MCP server](https://purrnet.dev/docs/services/ai-assistants), for searching the docs.

## Install

1. Download [the addon's zip](https://github.com/PurrNet/Cheetah-Godot/archive/refs/heads/main.zip).
2. In Godot's **AssetLib** tab, press **Import...** and pick the zip. Tick **Ignore Asset Root**, then press **Install**.
3. Turn on **Project > Project Settings > Plugins > PurrNet Cheetah**.
4. Press Play.

By hand instead: unzip it and copy its `addons/purr` and `addons/purrnet` folders into your project's `addons` folder, so that the file
`res://addons/purr/plugin.cfg` exists. One copy only: a folder one level too deep (`addons/purr/purr/` or
`addons/addons/purr/`) beside another makes Godot load the addon twice. Then tick the plugin as in step 3.

On a machine that never opens the editor (a CI runner), write the plugin's two lines into `project.godot` yourself:
[Tests without a window](docs/testing.md#set-up-the-project-without-the-editor).

The addon downloads `purr`, which builds your game, the first time it's needed. Play waits until it is there.

To update, close Godot, delete `addons/purr` and `addons/purrnet`, and copy the new ones in their place. Copied over the old ones,
files the new version no longer has stay behind, and a C# project then doesn't compile. Coming from PurrNet Simulation (0.15 or
older), also rename the `[purr]` section of `project.godot` to `[cheetah]`, and `PurrNet.Simulation` to
`PurrNet.Cheetah` in C# scripts and the `.csproj`.

## What you get in the editor

- **The Cheetah panel**, at the bottom: the PurrNet project your game is linked to, and mistakes in simulated scripts and in scenes as
  you save them, each a double-click away from its line.
- **Project > Tools > Cheetah**: build, check, see the order your code runs in, build a dedicated server.
- **The debugger's Cheetah tabs**: where each tick's time goes, and time travel.
- **Export**: your exported game brings its match along. There is nothing to set up.
