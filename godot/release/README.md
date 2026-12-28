# PurrNet Cheetah for Godot

Add multiplayer prediction and rollback to a Godot 4.5 or newer project. Write the simulation in GDScript or C#.

**Docs**: [purrnet.dev/docs/cheetah](https://purrnet.dev/docs/cheetah)

## Install with a coding agent

The steps under Install are clicks in the Godot editor, which an agent can't do. The same install as file edits and
commands is at `https://purrnet.dev/api/mcp?engine=godot` (GDScript)
or `https://purrnet.dev/api/mcp?engine=godot-csharp` (C#). Read that page before installing.

It needs no account. The address is also an [MCP server](https://purrnet.dev/docs/services/ai-assistants), for searching the docs.

## Install

1. Download the [Cheetah addon ZIP](https://github.com/PurrNet/Cheetah-Godot/archive/refs/heads/main.zip).
2. In Godot, choose **AssetLib > Import**, select the ZIP, tick **Ignore Asset Root** and press **Install**.
3. Enable **Project > Project Settings > Plugins > PurrNet Cheetah**.

You can also copy [addons/purr](addons/purr) and [addons/purrnet](addons/purrnet), which links your PurrNet project, into your project's `addons` folder. The plugin downloads the
compiler the first time you play.

Start with [GDScript](addons/purr/docs/getting-started.md) or [C#](addons/purr/csharp/docs/getting-started.md).
See the [guides](addons/purr/docs/index.md) and [update instructions](addons/purr/README.md#install).

## Optional sample

[Download Arena for Godot](https://github.com/PurrNet/Cheetah/releases/latest/download/purr-godot-arena.zip).
Extract it to a new folder, open `project.godot` and press **Play**. The project includes Cheetah.
