---
title: Known limits
features: []
---

What PurrNet Cheetah doesn't do yet, and what to do instead. Simulated code that uses something the match can't run is
refused before Play, at its line, with what to write. This page is for what you want to know before you choose it.

## Where your game runs

:::unity godot godot-csharp web
| A game for | Built on | The oldest it runs on |
|---|---|---|
| Windows, x64 | Windows | Windows 10 |
| Linux, x64 | Windows, Linux or macOS | Ubuntu 20.04, Debian 11 (or newer, where your engine's own player asks for it) |
| macOS, Apple silicon and Intel | macOS on Apple silicon | macOS 12 |
| Android, ARM64 and x64 | Windows, Linux or macOS | Android 10 |
| iOS | Windows, Linux or macOS, then Xcode on a Mac | iOS 15 |
| Web | Windows, Linux or macOS | Chrome, Edge, Firefox and Safari with WebAssembly threads and SIMD |

- A macOS game is one app for Apple silicon and Intel. Intel Macs are supported through the end of 2027, and later only
  if a release says so. If the game uses native libraries of your own, make each one universal. With an Apple
  silicon-only library, the game runs only on Apple silicon, and the build warns you.
- There are no builds for Windows or Linux on ARM, or for consoles.
- A dedicated server runs on Windows, Linux or macOS.
- The editor side runs on Windows 10, Ubuntu 20.04 or macOS 14 on Apple silicon, and newer.
:::

:::unity
- **An Android build needs Google's Android NDK**, r23 or newer. The build looks for it in `ANDROID_NDK_HOME`, in the Android
  SDK at `ANDROID_HOME`, and where Android Studio puts it. Without one, set `PURR_ACCEPT_ANDROID_LICENSE=1` before you
  start Unity: that accepts [Google's license](https://developer.android.com/studio/terms), and the build downloads what
  it needs, once.
:::

:::godot godot-csharp
- Cheetah is tested on **Godot 4.5, 4.6, 4.7 and 4.8**. It doesn't load in Godot 4.4 or older.
- **An Android export needs Google's Android NDK**, r23 or newer. The build looks for it in `ANDROID_NDK_HOME`, in the Android
  SDK of your **Editor Settings > Export > Android**, and where Android Studio puts it. Without one, turn on
  **Cheetah > Accept Android License** in the export preset's options: that accepts
  [Google's license](https://developer.android.com/studio/terms), and the export downloads what it needs, once. A build
  server can set `PURR_ACCEPT_ANDROID_LICENSE=1` instead.
:::

:::godot-csharp
- The **Web** row is for GDScript: Godot 4 can't export a C# game to the web.
:::

:::unreal
- **Packages are for Windows and Linux, x64.** Mac is written for and hasn't been run: if something fails there,
  [report it](https://github.com/PurrNet/Cheetah/issues). There is nothing for Android, iOS, consoles or the web.
- **Unreal Engine 5.6 to 5.9**, with Visual Studio's C++ compiler on Windows: the plugin comes as source and Unreal
  compiles it in your project. 5.8 and 5.9 are tested on Windows and Linux, 5.6 and 5.7 on Linux only.
:::

## Online play

- A room nobody hosts takes 2 to 64 players, each within about 400 ms of its region.
  [What a room takes](consensus.md#what-a-room-takes) has the whole list.
- In such a room every machine has the whole match, so a changed game could read what a player shouldn't see. For
  [hidden state](visibility.md) use a player host or a dedicated server.
- Everybody in a match runs the same build. A changed simulation is a new build for all of them.

## Movement and physics

- **Physics isn't your engine's own.** The match steps Box3D, which gives every machine the same result. Weights, friction
  and stacking feel close to your engine's and aren't equal to them: tune by playing. [Physics](physics.md) has the
  differences.
- **The match can slow down and pause, and can't run faster** than real time.

## Code that never ends

In the editor and in development builds, a loop that goes on for 10 seconds, or a function that keeps calling itself, ends
the match with an error that says where it is. So does an endless chain of events. Change what the loop waits for and
play again: nothing has to be restarted. A release build doesn't look for this, so it stays stuck there. Work that really
takes that long goes over several ticks.

:::unity
## In Unity

- Unity's own `NavMeshAgent`, `Rigidbody` and joints move only this machine's copy of an object. For what the match moves, use
  the package's components, such as `PurrNavMeshAgent`, `PurrRigidbody` and its joints.
- A `NavMeshObstacle` on a `Rigidbody` of Unity's own isn't in the match. Use a `PurrRigidbody` there.
- A terrain's trees have no colliders in the match. Put colliders on objects of their own.
- A tile's **Default Game Object** isn't in the match. Spawn a prefab for a tile that needs an object
  ([Tilemaps](tilemaps.md#not-in-the-match)).
- A prefab loaded from an asset bundle or Addressables isn't in the match. Keep simulated prefabs in `Assets`, or in a
  package whose prefabs your scenes, prefabs or data assets use.
- [Turning objects off](active.md#not-yet) has the cases `SetActive` doesn't cover yet.
:::

:::godot godot-csharp
## In Godot

- **One current scene.** The match can restart or replace it. To load another part of a level beside it, instantiate its
  `PackedScene` and free it when done ([Scenes](scene-loads.md)).
- `WorldBoundaryShape3D` and `SeparationRayShape3D` are refused. A wide flat box does a floor's work.
- A concave or height map shape is for a `StaticBody3D`, not for a body that moves.
- Agents do go around a [`NavigationObstacle3D`](navigation.md#doors-and-crates), and it can cut a hole in the ground. They go
  over a [`NavigationLink3D`](navigation.md#jumps-and-ladders). The rest of a `NavigationRegion3D` is as it was baked in the
  editor. For a level made in code,
  [your code gives the ground](navigation.md#ground-your-code-gives).
:::

:::web
## On the web

- There is no level editor. Your code makes the entities, and glTF files are read for the shapes the match collides with.
- WebAssembly threads need the page served with two headers: `Cross-Origin-Opener-Policy: same-origin` and
  `Cross-Origin-Embedder-Policy: require-corp`. The project's dev server and [a shared link](share-link.md) send them.
  On your own server, set them yourself. On itch.io, turn on **SharedArrayBuffer support** in the game's embed options.
  Without them the game runs on one thread, slower, and the browser's console says why.
- Phones' browsers haven't been tested on real devices.
:::

:::unreal
## In Unreal

- **Each level is a match of its own.** A player joins by code from the level the match plays, or from a menu level. Joining
  from another gameplay level isn't there: open a menu first.
- **No Box2D.** Hold 3D bodies in a plane, with **Project Settings > Physics > Default Degrees of Freedom** or a Purr
  Body's **Plane**, and a character with its movement's **Constrain to Plane**. The collision of Paper2D's sprites and tile
  maps works with it.
- **Purr Character Movement walks, jumps and falls.** It doesn't swim or fly, and `ACharacter` itself isn't simulated: put
  its Mesh and Animation Blueprint on a simulated Actor.
- **Characters go around each other by Use RVOAvoidance.** Detour Crowd (`UCrowdFollowingComponent`) isn't simulated: tick
  [Use RVOAvoidance](navigation.md#going-around-each-other) instead.
- A World Partition level is in the match whole. The match doesn't stream it by distance.
- One local player a machine: no split screen.
- Simulated C++ takes no pointers to values, `TOptional`, `TFunction`, or templates of your own.
- Motion Matching and Linked Anim Layers aren't read by the match.
:::
