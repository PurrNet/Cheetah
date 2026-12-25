---
title: Trying simulation edits together
features: [hot-reload]
---

**Shared Play** lets you change simulated code while everyone plays the same match. Save a method body, and the edit
goes into the match on every machine. Undo and save to go back.

- **In a [Consensus](consensus.md) room**, every player at Play in their editor can do it.
- **In a match one player hosts**, the host can.

## Play together

Open a room and join it as usual, from the same project. There is nothing to set up. When someone first saves a change,
each other machine asks whether to run their edits:

- **This match** takes every edit until the match ends.
- **Always in this project** never asks again on this machine.
- **No** keeps the code you have. The edit waits until you leave, and whoever saved it is told so.

**Say yes only to someone you trust: their code is compiled and run on your machine.** Edits are as protected as your
match's connection.

:::unity
The question is in the Unity editor. Change your answer in
**Project Settings → PurrNet Cheetah → Take the host's edits**.
:::

:::godot godot-csharp
The question is in the Godot editor, behind the game's window. To be asked again after **Always in this project**,
delete `.godot/purr/take-host-edits`.
:::

:::web
Each player runs the project's dev server and opens the game from it. The question is in the page. The room, its code
and the players stay as they were. To be asked again after **Always in this project**, delete
`node_modules/.purr/take-host-edits`.
:::

:::unreal
The question is a notification over the Unreal editor, behind the game's window where that is a window of its own. A
compiled Blueprint graph is shared as C++ is. To be asked again after **Always in this project**, delete
`Saved/Purr/TakeHostEdits.txt`.
:::

The edit goes in once every machine has built it. A built game can't take edits, so one in the match holds them back
too. Your project's files are never changed. In a match someone else hosts, your own changes go in after you leave.

:::unity godot godot-csharp unreal
### When several people edit

In a Consensus room, everyone's changes are in the match together, even in the same file. Undoing yours leaves theirs
in. If two of you change the same lines, the last save counts and the editor that made it says so. Your project doesn't
get their changes: share them through version control, as always.

Someone who stops Play and starts it again has only their own project's code. They can join the room again once they
have the changes the match runs.
:::

:::web
In a Consensus room, a page takes no edits: your change waits until the page has left the room.
:::

## What to change

Change the code inside methods: a speed calculation, a command's effect. Code that only shows things stays each
machine's own. A new field, file, scene, package or asset isn't sent, and you are told why: share it through
version control and start again. Shared Play isn't in exported games.
