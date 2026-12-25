# Cheetah Arena for Godot

Your game's GDScript or C# runs as a multiplayer match inside Godot, with the server in charge and your own moves shown
at once. You need Godot 4.4 or newer.

## Try the demo

Extract the [Arena sample](https://github.com/PurrNet/Cheetah/releases/latest/download/purr-godot-arena.zip)
into a new folder. Open `project.godot` in Godot and press **Play** to run, shoot crates and hit targets.

Press **Open** in its panel to let others in, and send them the room code it shows. They paste it in their own copy and
press **Connect**.

## Add it to your game

1. Download [the addon's zip](https://github.com/PurrNet/Cheetah-Godot/archive/refs/heads/main.zip), and in Godot's **AssetLib** tab press **Import...**, pick it, tick **Ignore Asset Root** and press **Install**.
2. Turn on **Project > Project Settings > Plugins > PurrNet Cheetah**.
3. Follow [Your first game](addons/purr/docs/getting-started.md): two scripts, about ten minutes.

More: [all the guides](addons/purr/docs/index.md), [C#](addons/purr/csharp/README.md),
[updating](addons/purr/README.md#install).

## Good to know

- The first Play downloads `purr`, which builds your game, and waits for it.
- Don't edit `addons/purr`: an update replaces it.
