---
title: Telemetry
features: [editor-integration]
engines: [unity, godot, godot-csharp, unreal]
---

Cheetah sends us anonymous usage data, so we know which engine versions to support and what to work on.

:::unity
It's the same kind that PurrNet Lion sends.
:::

## What is sent

| When | What |
|---|---|
| You open the project in the editor | Cheetah's version, the engine's version and your operating system |
| You open a room, or are in a match with others | Cheetah's version, the engine's, how it's connected (such as `Consensus` or `Direct`) and how many players are in it |

:::unity
Each also says whether it came from the editor or a build, and has two random-looking IDs:

- **Installation**: a random ID made on each machine. PurrNet Lion uses the same one.
- **Project**: a hash of the ID that Unity gave your project. It can't be turned back into a name.
:::

:::godot godot-csharp
Each also says whether it came from the editor or an exported game, and has a random ID made for your project on each machine. Nothing
in it says which project it is.
:::

:::unreal
Each also says whether it came from the editor or a packaged game, and has two random-looking IDs:

- **Installation**: a random ID made on each machine.
- **Project**: a hash of your project's **Project ID**. It can't be turned back into a name.
:::

We never send names, room codes, file names, code or anything a player types. Our server doesn't store IP addresses with it.

Builds of your game send the second row too, from your players' machines. Mention it in your game's privacy policy, or turn it off.

## Turn it off

:::unity
Untick **Project Settings > PurrNet Cheetah > Privacy > Send telemetry**, then build your game again. The setting is saved in the project,
so it's off for everyone who works on it.

If you use PurrNet Lion, **Tools > PurrNet > Misc > Disable Telemetry** turns off both.
:::

:::godot godot-csharp
Untick **Project Settings > Cheetah > Privacy > Send Telemetry**, then export your game again. The setting is saved in the project,
so it's off for everyone who works on it.
:::

:::unreal
Untick **Project Settings > Plugins > PurrNet Cheetah > Privacy > Send Telemetry**, then package your game again. The setting is saved in
the project, so it's off for everyone who works on it.
:::

## Never sent

- By a game or editor with no window, which includes dedicated servers
- Where the `CI` environment variable is `true`
- In web builds
- For a match you play alone, unless you open a room for it
