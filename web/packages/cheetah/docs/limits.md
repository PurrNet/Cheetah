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
- **[Agents](navigation.md#an-agent) don't walk links** between pieces of ground. They do go around each other and around
  [obstacles](navigation.md#doors-and-crates).
- **The match can slow down and pause, and can't run faster** than real time.

## Code that never ends

In the editor and in development builds, a loop that goes on for 10 seconds, or a function that keeps calling itself, ends
the match with an error that says where it is. So does an endless chain of events. Change what the loop waits for and
play again: nothing has to be restarted. A release build doesn't look for this, so it stays stuck there. Work that really
takes that long goes over several ticks.

## On the web

- There is no level editor. Your code makes the entities, and glTF files are read for the shapes the match collides with.
- WebAssembly threads need the page served with two headers: `Cross-Origin-Opener-Policy: same-origin` and
  `Cross-Origin-Embedder-Policy: require-corp`. The project's dev server and [a shared link](share-link.md) send them.
  On your own server, set them yourself. On itch.io, turn on **SharedArrayBuffer support** in the game's embed options.
  Without them the game runs on one thread, slower, and the browser's console says why.
- Phones' browsers haven't been tested on real devices.
