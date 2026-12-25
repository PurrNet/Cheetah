<!-- Written by the framework's docs tool from its shared page shared-play.md: edit that page and write it again, not this file. -->

# Trying simulation edits together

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

Each player runs the project's dev server and opens the game from it. The question is in the page. The room, its code
and the players stay as they were. To be asked again after **Always in this project**, delete
`node_modules/.purr/take-host-edits`.

The edit goes in once every machine has built it. A built game can't take edits, so one in the match holds them back
too. Your project's files are never changed. In a match someone else hosts, your own changes go in after you leave.

In a Consensus room, a page takes no edits: your change waits until the page has left the room.

## What to change

Change the code inside methods: a speed calculation, a command's effect. Code that only shows things stays each
machine's own. A new field, file, scene, package or asset isn't sent, and you are told why: share it through
version control and start again. Shared Play isn't in exported games.
