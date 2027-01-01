---
title: PurrNet Cheetah
features: []
---

PurrNet Cheetah runs your game's code as a deterministic match. Every machine runs the same match, with prediction
and rollback, and the world is checked every tick. You write your engine's own language as you know it: a
{{simulated-class}} is part of the match, and the rest of your code is this machine's, as it always was.

New here? Make [your first game](getting-started.md): install, a first simulated script, Play, and a second machine
joining. Then read [Simulated scripts](scripts.md).

:::unity godot web
Want friends or viewers to play it? [Share a link](share-link.md): a web build goes online with one command and no
account, and rooms work in it.
:::

:::unity
## Cheetah and Lion

PurrNet has two ways to make a Unity game multiplayer:

- **PurrNet Cheetah**, this package, runs your gameplay as one match, the same on every machine. Prediction and
  rollback are done for you.
- **PurrNet Lion** syncs the objects and values you choose, with a `NetworkManager`, RPCs and SyncVars. It is the
  library long known simply as PurrNet, and its package, menus and code are still called `PurrNet`.

Cheetah doesn't need Lion. The two setups differ only in who connects the players, and your simulated code is the same
in both:

- **Standalone**: Cheetah on its own connects the players. `Session.Open()` gives a
  [room code](getting-started.md#online-with-a-room-code) and `Session.Join(code)` joins it, with no account or linked
  project while you play in the editor. Start here for a new game.
- **With Lion**: Lion's `NetworkManager` connects the players, and the match runs over that connection.
  [Keep your NetworkManager and lobby](network.md#a-player-hosted-game-with-networkmanager), with your RPCs and SyncVars
  beside the match.

In these pages, **Lion** is that library, and **PurrNet** is the family both belong to, with the relay and services
they share.

## Samples

- The **Arena** sample (Package Manager > PurrNet Cheetah > Samples) is a shooter for up to four players to open and
  play, with walls, a host and join menu, and each script commented.
- [Consensus Sprint](consensus.md) is a two-player race through the relay with no player server.
:::

## Start

| Page | What it answers |
|---|---|
| [Your first game](getting-started.md) | Install, a first script, press Play, play with someone |
| [A whole small game](shooter.md) | An arena shooter: players who move and shoot, hits, a score, a HUD and effects |
| [Installing and upgrading](upgrade.md) | The package and `purr` as a pair, and moving to a new version |
| [Known limits](limits.md) | The systems a game runs on, and what isn't there yet in your engine |

:::unity
| Page | What it answers |
|---|---|
| [Making your scripts simulated](porting.md) | **Make Simulated** (or `purr port`): a `MonoBehaviour` changed into a simulated class |
| [What the simulation takes of an object](hints.md) | The **S** on a simulated component's header and the dot in the Hierarchy |
:::

:::godot godot-csharp
| Page | What it answers |
|---|---|
| [Making your scripts simulated](porting.md) | Moving an ordinary Godot script or game into the match, and what each thing becomes |
:::

:::web
| Page | What it answers |
|---|---|
| [Making your scripts simulated](porting.md) | `purr port`: moving the classes of a game you have into the match, and what each thing becomes |
:::

:::unity godot godot-csharp unreal web
| Page | What it answers |
|---|---|
| [Telemetry](telemetry.md) | The anonymous usage data Cheetah sends, and how to turn it off |
:::

## Simulated code

| Page | What it answers |
|---|---|
| [Simulated scripts](scripts.md) | Which class to extend, what is the match's and what is this machine's, what runs each tick, the types a field may have |
| [Spawning, owners and finding objects](spawning.md) | An object for each player, removing it, owners and players, finding objects, parents, teleporting |
| [Commands and ownership](commands.md) | Buttons and menus that change the match, and who may send them |
| [Events](events.md) | Events between objects, the built-in ones, and handlers on this machine |
| [What only this machine shows](views.md) | Animation, sound, UI, and showing or hiding an object, beside the match and never in it |
| [Effects](effects.md) | Particles and sounds made on each machine once the tick has run |
| [Simulated classes under other classes](inheritance.md) | Abstract and virtual classes, overrides, finding every one of a base |
| [The match clock, pausing and slow motion](time-scale.md) | The match's time, and pausing it on every machine |
| [Finishing a match and its result](match-result.md) | Ending the match for everyone, and who won |
| [Waiting in the match's time](coroutines.md) | Waits and timers that agree on every machine |
| [Random numbers](random.md) | Random numbers every machine draws alike |
| [Cheats and developer tools](dev.md) | Inspect a match and send development commands from the console |
| [Lists, maps and sets in match state](collections.md) | Collections in the match, and what each engine takes |
| [Text and numbers](text.md) | Text and numbers written the same on every machine |
| [What this machine saved](saved.md) | A high score or a setting, this machine's and out of the match |

:::unity
| Page | What it answers |
|---|---|
| [Turning objects off](active.md) | `SetActive(false)` and `enabled = false`: a child you only show or hide, objects of the match, pools and physics |
| [Long work on another thread](workers.md) | Call a `[Worker]` method and `await` its result, with or without a match |
| [Read-only data assets](scriptable-objects.md) | `ScriptableObject` assets read in simulated code |
| [Curves](curves.md) | An `AnimationCurve` or a `Gradient` read in simulated code |
:::

:::unreal
| Page | What it answers |
|---|---|
| [Read-only data assets](scriptable-objects.md) | A `UDataAsset`'s values read in simulated code |
| [Curves](curves.md) | A curve's asset, or one drawn in Details, read in simulated code |
:::

:::godot godot-csharp
| Page | What it answers |
|---|---|
| [State machines](state-machines.md) | Different code depending on what an object is doing |
| [Long work on another thread](workers.md) | A worker and its result, with or without a match |
| [Call a native function](native-functions.md) | A buffer of values worked on in native code |
| [Turning objects off](active.md) | `process_mode` set in simulated code: nodes under it, physics, nodes saved off, a pool |
:::

:::unity godot-csharp
| Page | What it answers |
|---|---|
| [LINQ in a simulated game](linq.md) | LINQ over the match's collections |
:::

:::godot godot-csharp
| Page | What it answers |
|---|---|
| [Read-only data assets](scriptable-objects.md) | Your own `Resource` files (`.tres`) read in simulated code |
:::

## The world

| Page | What it answers |
|---|---|
| [Input](input.md) | Each player's keys, buttons and sticks, read in the match |
| [Which scenes a match plays](scenes.md) | The scenes a match starts with, loading others, starting a round over |
| [Restarting, the next level, and scenes beside each other](scene-loads.md) | A scene loaded from the match's code on every machine at one tick, each player joining it, an object kept across loads |
| [Physics](physics.md) and [2D physics](physics2d.md) | Bodies, colliders, joints, queries and characters, the same on every machine |
| [Animation the match depends on](animator.md) | Animations every machine agrees on, with their events and bones |
| [Behavior trees](behavior-trees.md) | AI that decides the same on every machine |
| [Navigation](navigation.md) | Agents that walk where you send them, paths over walkable ground, the nearest walkable point |
| [Procedural geometry](geometry.md) | Meshes made in code, and colliders made from them |
| [Endless worlds](chunks.md) | Chunks streamed to the players near them |

:::godot godot-csharp
| Page | What it answers |
|---|---|
| [Cars and wheels](cars.md) | A body held up and driven by its wheels |
| [VR: a headset and hands](vr.md) | A headset and two hands as a player's input |
:::

## Playing together

:::unity godot web
| Page | What it answers |
|---|---|
| [A link anyone can play](share-link.md) | A web build online with one command, and a link that puts people in your room |
:::

| Page | What it answers |
|---|---|
| [Where a match is played](network.md) | Rooms on the relay, your own network, dedicated servers, the host leaving |
| [A game's settings](settings.md) | How fast it ticks, how many play, how clients keep up, host migration |
| [Playing together with Consensus](consensus.md) | A match with no player server |
| [Cheating: what works and what doesn't](cheating.md) | What a cheater can do in your game, and what stops them |
| [Check a finished match](check-match.md) | Who really won, from purrnet.dev instead of a player's machine |
| [Check every match automatically](check-every-match.md) | A call to your server when a match ends |
| [Run the check yourself](run-checks-yourself.md) | Replaying matches on your own machines |
| [Ranked matches: choose who plays](ranked-matches.md) | A pass for each account your matchmaker put together |
| [Who may join a match](who-joins.md) | Your own check of an account or a password |
| [When a join is refused](refused-join.md) | The sentence the joiner reads, and what each means you do |
| [Hiding state from players](visibility.md) | Keeping something from a player so it can't be cheated out |
| [Trying simulation edits together](shared-play.md) | Editing one running match together |
| [Sharing simulation libraries](shared-libraries.md) | One piece of simulation used by several games |

## Making it

| Page | What it answers |
|---|---|
| [Testing your game](testing.md) | Tests that start a match and press keys, the desync check, checkpoints, replays |

:::unity godot godot-csharp unreal
| Page | What it answers |
|---|---|
| [Sharing a Windows build](windows-build.md) | The error `0xc0e90002`, and signing a game so Windows runs it |
:::

:::unity
| Page | What it answers |
|---|---|
| [Running the match without Unity](run-without-unity.md) | `purr run`: press keys, read values, several players and timings from a command line, for you or an AI agent |
:::
