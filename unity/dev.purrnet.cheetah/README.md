# PurrNet Cheetah

Your game's C# runs as a deterministic match inside Unity. Every machine runs the same match, with prediction
and rollback, and the world checked every tick. You write Unity's C# as you know it. A script is
part of the match when its class derives from `SimulatedIdentity` instead of `MonoBehaviour`.

**Documentation**: [your first game](Documentation~/getting-started.md) gets a match running in about ten minutes.
[Documentation~/index.md](Documentation~/index.md) lists a page per feature, among them [a whole small
game](Documentation~/shooter.md) (players, shots, hits, a score, a HUD and effects) and [testing
it](Documentation~/testing.md). They are in the package's `Documentation~` folder, beside this file.

**[Consensus Sprint](Documentation~/consensus.md)** lets two players race through the relay without a player server.
Try it in a fresh project because the sample sets the game's tick rate to 60 Hz and player limit to two.

**A sample game**: in Window > Package Manager, select **PurrNet Cheetah**, open **Samples** and import **Arena**, a
small shooter for up to four players. Open its `Arena.unity` and press Play. Its HUD uses Unity UI: in a minimal Unity 6
project, install **Unity UI** (`com.unity.ugui` 2.0.0) by package name first.

**Docs**: [purrnet.dev/docs/cheetah](https://purrnet.dev/docs/cheetah)

## Install with a coding agent

The steps under Install are clicks in the Unity editor, which an agent can't do. The same install as file edits and
commands is at `https://purrnet.dev/api/mcp?engine=unity`. Read that page before installing.

It needs no account. The address is also an [MCP server](https://purrnet.dev/docs/services/ai-assistants), for searching the docs.

## Install

You need Unity 6000.0 or newer, and [git](https://git-scm.com/downloads), which Unity installs packages with.

In Window > Package Manager, press **+** > **Install package from git URL...** and paste:

```
https://github.com/PurrNet/Cheetah-Unity.git
```

Then choose who connects the players. Your simulated code is the same either way, and you can switch later. If you're not
sure, or have never used [PurrNet Lion](Documentation~/index.md#cheetah-and-lion), choose standalone.

**Standalone**: Cheetah on its own connects the players. Install just Cheetah, and leave any `NetworkManager` and
transport out of the scene. That covers solo play, [relay rooms](Documentation~/network.md#rooms-on-purrnets-relay),
[direct UDP](Documentation~/network.md#your-own-network-no-relay) and [dedicated servers](Documentation~/network.md#dedicated-servers).

**With Lion**: you also use PurrNet Lion, the library with the `NetworkManager`, RPCs and SyncVars. Keep your
[NetworkManager](Documentation~/network.md#a-player-hosted-game-with-networkmanager), transport and lobby. Cheetah detects the Lion package
(called **PurrNet** in the Package Manager, 1.26 or newer) and uses the manager's connection.

- If you don't have Lion yet, install it through the same Package Manager menu. Cheetah never installs or updates it
  for you.
- One version that also supports [Consensus](Documentation~/consensus.md) is
  `https://github.com/PurrNet/PurrNet.git?path=/Assets/PurrNet#v1.27.0-beta.13`.
- Use the package version of Lion. A copy under `Assets/` can cause duplicate player types.

To pin a release, add its tag: `https://github.com/PurrNet/Cheetah-Unity.git#vX.Y.Z` (a tag from
[the releases](https://github.com/PurrNet/Cheetah-Unity/tags)).

The `purr` command, which builds your game, comes with the package. The editor downloads the right version the first
time it needs it, and Play waits until it is there.

For generic attributes like `[On<T>]`, Cheetah writes `-langversion:11` (Unity 6000.5 and newer; `preview` before
that) to `Assets/csc.rsp` and to a `csc.rsp` beside each game `.asmdef`. If scripts already use these attributes on first open, Unity may print
CS8652 several times and report `Tundra build failed` before recompiling successfully in the same run.
If CS8652 persists, check the affected assembly's file. Cheetah preserves an explicit language version.
Commit the generated files with your scripts or [create them before the first batch run](Documentation~/testing.md#the-assemblies)
to avoid those messages.

## Play online

```csharp
Session.Open();         // Opens a room. PurrRunner.current.room is its code, once it's open
Session.Join(code);     // Joins it, from anywhere
```

In the editor this works in a new project with no account and no linked project. So does a web build on a temporary link,
which is the quickest way to play with others: [play it from a link](Documentation~/share-link.md). Before any other
build, link a free PurrNet project in Project Settings > PurrNet Cheetah: it can't open or join rooms without one. Ports
and IP addresses (`Session.Open(7777)`, `Session.Connect(address)`) are for a local network or your own servers. More in
[your first game](Documentation~/getting-started.md#online-with-a-room-code).

## Next

[Your first game](Documentation~/getting-started.md): two scripts, a scene, Play, and a second player. Then
[Documentation~/index.md](Documentation~/index.md) for a page per feature.

To check gameplay from a command line, or have an AI agent do it, see
[Running the match without Unity](Documentation~/run-without-unity.md).
