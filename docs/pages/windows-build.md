---
title: Sharing a Windows build
features: [player-export]
engines: [unity, godot, godot-csharp, unreal]
---

A Windows game made with Cheetah has two more DLLs: `purr_embed.dll`, which runs the match, and `game.dll`, your
simulated code. Both are built on your PC and nobody has signed them, so to Windows they are new files from an unknown
publisher. Some players' PCs refuse such files.

## What a player sees

- **`purr_embed.dll is either not designed to run on Windows or it contains an error`**, with the error status
  `0xc0e90002`. The file isn't broken: that number means an Application Control policy blocked it. On a home PC that is most
  likely **Smart App Control**, a part of Windows 11 that blocks unsigned programs it doesn't know. The player finds it in
  **Windows Security > App & browser control**.
- **Windows protected your PC**. That's SmartScreen, which warns of a downloaded program it hasn't seen before. The
  player can go on with **More info > Run anyway**.

Your own PC may show neither, so try the build on another one before you send it out.

## Sign the build

Windows runs what is signed with a certificate from a provider it trusts. Sign the game's program and every DLL that
isn't signed yet, not the program alone: Smart App Control checks each file as it's loaded.

1. Get a certificate for signing code. [Microsoft compares the ways to get one](https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/code-signing-options),
   with their prices and the countries each is for. One you made yourself works on no other PC.
:::godot godot-csharp
2. Install the Windows SDK, which has `signtool.exe`, and give Godot its path in **Editor Settings > Export > Windows >
   signtool**.
3. In the Windows export preset turn on **Codesign > Enable**, and fill in the certificate below it. Godot then signs the
   program and Cheetah's DLLs each time it exports.
:::
:::unity
2. Build the game.
3. Sign the files with `signtool.exe`, from the Windows SDK, as your certificate's provider says. Cheetah's two DLLs are in
   `<your game>_Data/StreamingAssets/Purr`.
:::
:::unreal
2. Package the game.
3. Sign the files with `signtool.exe`, from the Windows SDK, as your certificate's provider says. Every level with a match
   has its own `purr_embed.dll` and `game.dll`.
:::
4. See what is left. In PowerShell, in the build's folder, this lists every program and DLL with no valid signature:

   `Get-ChildItem -Recurse -Include *.exe,*.dll | Get-AuthenticodeSignature | Where-Object Status -ne Valid`

Sign again after each build, as each makes the files anew. SmartScreen can still warn of a signed game until enough
people have run it.

## Without a certificate

:::unity godot
- **Publish a web build.** It runs in the browser, so Windows has nothing to block:
  [A link anyone can play](share-link.md) puts one online with one command.
:::
- **Playtests with friends**: a player can turn Smart App Control off in **Windows Security > App & browser control**. It
  protects the whole PC, so ask that only of people who know what it does.
