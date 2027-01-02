<!-- Written by the framework's docs tool from its shared page limits.md: edit that page and write it again, not this file. -->

# Known limits

What PurrNet Cheetah doesn't do yet, and what to do instead. Simulated code that uses something the match can't run is
refused before Play, at its line, with what to write. This page is for what you want to know before you choose it.

## Where your game runs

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

- Cheetah is tested on **Godot 4.5, 4.6, 4.7 and 4.8**. It doesn't load in Godot 4.4 or older.
- **An Android export needs Google's Android NDK**, r21 or newer. The build looks for it in `ANDROID_NDK_HOME`, in the Android
  SDK of your **Editor Settings > Export > Android**, and where Android Studio puts it. Without one, turn on
  **Cheetah > Accept Android License** in the export preset's options: that accepts
  [Google's license](https://developer.android.com/studio/terms), and the export downloads what it needs, once. A build
  server can set `PURR_ACCEPT_ANDROID_LICENSE=1` instead.

- The **Web** row is for GDScript: Godot 4 can't export a C# game to the web.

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

## In Godot

- **One current scene.** The match can restart or replace it. To load another part of a level beside it, instantiate its
  `PackedScene` and free it when done ([Scenes](scene-loads.md)).
- `WorldBoundaryShape3D` and `SeparationRayShape3D` are refused. A wide flat box does a floor's work.
- A concave or height map shape is for a `StaticBody3D`, not for a body that moves.
- Agents do go around a [`NavigationObstacle3D`](navigation.md#doors-and-crates), and it can cut a hole in the ground. They go
  over a [`NavigationLink3D`](navigation.md#jumps-and-ladders). The rest of a `NavigationRegion3D` is as it was baked in the
  editor. For a level made in code,
  [your code gives the ground](navigation.md#ground-your-code-gives).
