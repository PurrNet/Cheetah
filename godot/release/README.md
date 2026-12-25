# PurrNet Cheetah for Godot

Add multiplayer prediction and rollback to a Godot 4.4 or newer project. Write the simulation in GDScript or C#.

## Install

1. Download the [Cheetah addon ZIP](https://github.com/PurrNet/Cheetah-Godot/archive/refs/heads/main.zip).
2. In Godot, choose **AssetLib > Import**, select the ZIP, tick **Ignore Asset Root** and press **Install**.
3. Enable **Project > Project Settings > Plugins > PurrNet Cheetah**.

You can also copy [addons/purr](addons/purr) into your project's `addons` folder. The plugin downloads the
compiler the first time you play.

Start with [GDScript](addons/purr/docs/getting-started.md) or [C#](addons/purr/csharp/docs/getting-started.md).
See the [guides](addons/purr/docs/index.md) and [update instructions](addons/purr/README.md#install).

## Optional sample

[Download Arena for Godot](https://github.com/PurrNet/Cheetah/releases/latest/download/purr-godot-arena.zip).
Extract it to a new folder, open `project.godot` and press **Play**. The project includes Cheetah.
