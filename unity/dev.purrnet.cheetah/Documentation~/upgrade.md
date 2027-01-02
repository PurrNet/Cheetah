<!-- Written by the framework's docs tool from its shared page upgrade.md: edit that page and write it again, not this file. -->

# Installing and upgrading

The package and the `purr` command go together: `purr` builds your game, and each version of the package fits one
version of it. A released package downloads its own `purr` the first time it's needed, and the build waits for it.
Each version is kept in its own folder under your local application data (`PurrNet/Cheetah/purr/`), so projects on
different versions don't get in each other's way, and a Unity, a Godot and a web project of one version share it.

## Installing

In Unity, open **Window > Package Manager**, press **+** > **Install package from git URL...**, and add:

```
https://github.com/PurrNet/Cheetah-Unity.git
```

To pin a specific release, add its tag: `https://github.com/PurrNet/Cheetah-Unity.git#vX.Y.Z` (a tag from
[the releases](https://github.com/PurrNet/Cheetah-Unity/tags)).

Cheetah runs standalone, or with your existing PurrNet Lion package. [Choose your setup](getting-started.md#1-install).
The editor fetches the matching `purr` on first use and shows progress in Background Tasks. Play waits for it.

## Another purr

A `purr` you built yourself, or a cache of your own on a build server, is named here. It must be the version of the
package, or a development build of it: another one is refused, with both versions.

On a build server, or for one run, name it in the `PURR_COMMAND` environment variable. That comes before the project's own
setting. `PURR_TOOLCHAINS` names the folder downloads are kept in.

The setting is in **Project Settings > PurrNet Cheetah**.

## What purr writes

The editor builds the game each time a script, a `.purr` file, a prefab or a scene is saved, and writes the C# of
your game's types (its components, singletons, events and commands) into `Packages/dev.purrnet.cheetah.generated`.

That folder is purr's: it changes with your game, and an edit there doesn't last. Each C# file in it starts by saying
so:

```csharp
// Packages/dev.purrnet.cheetah.generated is purr's: purr unity writes it of the game's types, and an edit here
// doesn't last. Where it doesn't compile after dev.purrnet.cheetah or purr changed, run
// `purr unity Assets -o Library/Purr --assets Assets --dev` in the project's folder, with a purr built from the
// package's sources: it writes the folder again. Deleting the folder does too, where the project compiles without it.
```

Put your own scripts in `Assets`, never in that folder.

## Upgrading

While a newer release is out, the main toolbar has an orange update button beside Cheetah's version (if you
installed from the git URL; a package you added by hand only says that one is out). Press it, or update
the package version in Package Manager (or its tag in `Packages/manifest.json`). The editor fetches the new
version's `purr`, builds the game with it, and writes `Packages/dev.purrnet.cheetah.generated` again as the new
package needs it. (If you set `PURR_COMMAND` or a custom path in Project Settings, update it to the matching version or
clear it so the package uses its own.)

If the editor was open while you upgraded, it does the same by itself: where the folder no longer compiles (it names a
type the new package doesn't have, for example `CS0234: The type or namespace name 'PurrMeshAttribute' does not exist`),
the editor has purr write the folder again, Unity compiles it, and your scripts load. You don't need to do anything.

## From 0.60 and older

**A spinning body whose weight isn't at its middle** now goes as fast as your code says. Its spin gave it another speed in
the tick it was made and, in 3D, when its colliders changed. Take out what made up for it.

**A clip that turns a hitbox on and off**, changes a collider or sets a field of your simulated class now does so in the match
too. Take out the code that made up for it.

**A state that `Play` or `CrossFade` starts** now shows its first frame for a tick before it moves on, as in Unity, so its
clip events, and the hits they time, come a tick later. So does an event at the very start of a state that a transition with
a duration goes to. If a hit has to land when it did, move its event earlier in the clip.

**A state's `normalizedTime`** no longer counts its **Cycle Offset**, as in Unity. Add the offset where your code needs it.

**A transition or `CrossFade` whose duration is a part of a state's length** now goes by that state's **Speed** too, as in
Unity: at a Speed of 2 it takes half as long.

**A state that `Play` or a transition of zero duration leaves** now still fires the clip events of its last tick, as in Unity.

**An Animator state with no clip** now lasts one second, as in Unity, where a transition with an **Exit Time** left it a tick
later. A state's `length` now counts its speed, as in Unity.

## From 0.59 and older

**Animations look smoother, and show up to a tick later**: a character's bones now move between ticks, in step with its body.

**A clip that swaps sprites or changes colours, materials, lights or blend shapes** now shows it on every machine. Take out
the second `Animator` or the script that played them.

## From 0.58 and older

Players now hear each other's inputs a little before the tick they're for. A changed client could see an input early and
answer it. Turn **Early Inputs** off in [the game's settings](settings.md) where that would be unfair, such as in a game
decided by what two players do in the same tick.

**In a game with [`shards`](settings.md)**, `[Local]` methods and `PurrEvents.Subscribe` now hear every event sent to the
match, from any region, where only the players near that region heard it before. If one should stay with the players nearby,
send it to an object there instead, or check the distance in the handler. What reaches whom, and what it costs, is in
[Events](events.md#in-a-world-split-between-servers).

**An object under one that isn't simulated** now has its local place on that one, as in your engine, not the world's: take out what your code did to make up for it.

**Two Physics Materials** now mix as their **Friction Combine** and **Bounce Combine** say, as in Unity, in 3D and 2D. In 3D
that's the average of the two unless you set it, so bodies slide a little differently, and a ball bounces half as much off a
floor with no material. Set the ball's Bounce Combine to **Maximum** for the bounce it had. A match saved or recorded before
the update goes on by the old rule.

**Linear and Angular Damping** now slow a body as much as in Unity, where they slowed it less before. If you raised them to
make up for that, lower them again.

**A body spins as fast as your project lets it**, as in Unity: in 3D the **Default Max Angular Speed** (Project Settings >
Physics), in 2D the **Max Rotation Speed** (Project Settings > Physics 2D). Before, each could turn 45 degrees a tick, whatever
those said. Many an older project has 7 radians a second there, about one turn, so its fast bodies now spin slower. Raise it for
all of them, or for one with `rb.maxAngularVelocity = 50;` in simulated code. Where the project's limit is high, as a new
one's is, a body may now turn up to 90 degrees a tick.

**A kinematic body moved with `MovePosition` or `MoveRotation`** now says how fast it goes (`linearVelocity`,
`angularVelocity`), as in Unity. Set `isKinematic = false` and it flies on at that speed, where it stopped before. To let it
go at rest, set both to zero there too.

**Root motion of an object under a scaled one** now goes as far as in Unity. A body's left out the scale of what is above it.

**A 2D collider of several shapes** (a `PolygonCollider2D` that isn't convex, an `EdgeCollider2D` of several segments, a
tilemap's, a composite) now sends one Enter and one Exit, and one Stay a step, as in Unity, where each of its shapes sent its
own before. Code that worked around that, such as a count of the shapes touched, can go.

**A 2D cast** (`Collider2D.Cast`, `Rigidbody2D.Cast`, `BoxCast`, `CircleCast`, `CapsuleCast` and their All forms) from where a
body rests now goes along the floor and meets the wall ahead, as in Unity, where a box met the floor at a `distance` of 0
before. Where a cast starts in a collider, its `normal` is now the way out of it, as in Unity. Code that skipped the floor's
hit can go.

**A `PurrRigidbody` or `PurrRigidbody2D` under another object** now goes along where your code moves, turns or scales that
object, as in Unity, where it stayed behind before. Code that moved those bodies as well can go. To leave one behind, take it
out first with `SetParent(null)`.

**A `CharacterController`'s Material** now counts for what touches it, as in Unity, where it had a friction of 0.6 and no bounce.

**More project settings** now count where you changed them: Physics' **Sleep Threshold**, and Physics 2D's **Linear Sleep
Tolerance** and **Max Translation Speed**.

**An Animator now starts in its default state**, as in Unity, where it followed an **Entry** transition whose conditions held at
the start. Entry transitions still count each time the state machine is entered later. From Unity 6.4 the controller's
**Evaluate Transitions On Start** decides.

**Humanoid animation**: a state's **Foot IK** now counts, and a layer whose Avatar Mask has the root off leaves the hips to the
layer under it, both as in Unity.

**The build now warns of every physics and animator setting you changed that does nothing in the match**, such as **Exclude
Layers** or **IK Pass**. Nothing plays differently.

**A player in a `.purr` file's component, event or struct** is a `PlayerID` in C#, where it was a `uint`.

A program of your own in C that runs matches with `purr/session.h` sends packets where it sent local data. Each packet has a
type, a number you choose:

| Before | Now |
|---|---|
| `purr_session_listen_data(s, receive, user)` | `purr_session_hear_packets(s, &type, 1, receive, user)`. `receive` is given the packet's type in place of the sender's connection |
| `purr_session_send_data(s, data, size)` | `purr_session_send_packet(s, type, NULL, 0, data, size)`, which returns `PURR_PACKET_SENT` or why it wasn't sent |
| `purr_session_data_generation(s)` | `purr_session_generation(s)` |

## From 0.55 and older

A match no longer starts by itself as a level loads: it starts when
[something starts it](network.md#what-starts-a-match), the start flags or your code. With no flag set and no call to
`Session`, pressing Play starts no match and spawns no player.

- **A scene with no runner** used to play alone. Add **GameObject > PurrNet Cheetah > Runner**, whose start flags start a
  match when you press Play, or call `Session.Start()`.
- **A runner with both start flags on None** used to play alone too. Now it waits for your code: `Session.Start()`,
  `Session.Open()` or a join. `Session.Open()` with no match starts one, so a menu needs no `Session.Start()` before it.
- **A menu's Play button** that only loads a level now calls `Session.Start()` first
  ([A menu before the match](scenes.md#a-menu-before-the-match)).
- **Tests** that make a `PurrRunner` call `Session.Start()` after it.
- **Hosting Mode** has two more choices, **Dedicated Server** and **Single Player**. A game that always calls
  `Session.Connect` to reach your server keeps working as it is; with **Dedicated Server** the start flags also run your
  server and join it as you press Play.
- **With Lion's `NetworkManager`**, its own start flags decide, as before. `StartServer` with no client now runs the match
  with no player of that machine's in it. For a host who plays, call `StartHost`.

## From PurrNet Simulation (0.15 and older)

The package was called `dev.purrnet.simulation` and its C# namespace `PurrNet.Simulation`. Your scenes and prefabs keep
working as they are; the names change by hand, once. Close Unity, and in the project's folder:

1. In `Packages/manifest.json`, replace the `dev.purrnet.simulation` line with
   `"dev.purrnet.cheetah": "https://github.com/PurrNet/Cheetah-Unity.git"`.
2. Delete the folder `Packages/dev.purrnet.simulation.generated`. Left there, it stops the project from compiling
   (`CS0234: The type or namespace name 'Simulation' does not exist in the namespace 'PurrNet'`).
3. In your scripts, replace `PurrNet.Simulation` with `PurrNet.Cheetah`. An assembly definition that names
   `PurrNet.Simulation.Runtime`, or another of the package's, needs the same.
4. Rename `ProjectSettings/PurrSimulationProject.asset` to `PurrCheetahProject.asset`, and
   `UserSettings/PurrSimulation.asset` to `PurrCheetah.asset`, where they exist. Replace `PurrNet.Simulation` with
   `PurrNet.Cheetah` inside them too.

Then open the project: the editor fetches the new `purr` and writes the new generated folder.

## When the folder doesn't compile

Unity loads none of your project's scripts while one doesn't compile, and that includes the package's own editor code.
When the editor can't mend the folder by itself, the Console says why, as an error, once:

| It says | What to do |
|---|---|
| `... doesn't compile with dev.purrnet.cheetah 0.1.0 (...), and purr (<its path>, built by <its version>) wrote it again as it was ... this purr and the package don't fit` | The purr the editor uses is not the one built with this package. Name the right one in Project Settings > PurrNet Cheetah (or `PURR_COMMAND`): the folder is written again as soon as it is there |
| `... doesn't compile (...) ... turn on Build while editing ... or run purr unity ...` | Turn on Build while editing in Project Settings > PurrNet Cheetah, or run the command it gives in your project's folder |
| `... doesn't compile (...) ... which purr writes again as soon as it is found. The purr command isn't found ...` | Name purr as the sentence says |
| `<a file> doesn't compile, and it is in Packages/dev.purrnet.cheetah.generated ... but purr didn't write it` | A file of yours is in purr's folder: move it into `Assets`, or delete it |

If you open a project whose folder doesn't compile, nothing of the package can run before Unity has compiled it, so
nothing is said in the Console: Unity's own error names a file in the folder, and that file's first lines say what to
run. Run it in the project's folder, with the purr built from the package's sources:

```
purr unity Assets -o Library/Purr --assets Assets --dev
```

Or delete `Packages/dev.purrnet.cheetah.generated`, where none of your own scripts names your game's types: the
project then compiles without it, and the editor writes it again. Unity's Safe Mode, which the editor offers when a
project doesn't compile, runs no code of your project or its packages, so it can't write the folder either: leave it,
or run the command first.

On a build server, where Unity runs in batch mode, add `-ignoreCompilerErrors` to the game's build: Unity then loads the
package's editor code, which compiles, the build writes the folder again, and the next launch compiles it.

```
Unity -batchmode -nographics -quit -projectPath <project> -ignoreCompilerErrors -executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch
```

Without it, Unity stops at the first compile with `Scripts have compiler errors.` and runs nothing of the package.
