# The arena demo

A small game for two to four players in `unity/Demo`, written as [simulated scripts](../dev.purrnet.cheetah/Documentation~/index.md). Windows, Unity 6000.0.85f2, and a checkout near the drive's root (`C:\src\Cheetah`, say): the player's build runs Unity's Burst compiler, which opens no path longer than 259 characters.

1. `node unity/demo.mjs setup --purrnet <PurrNet's Assets/PurrNet folder>` builds purr and brings PurrNet's package into the project (later runs can leave out `--purrnet`).
2. Open `unity/Demo` in Unity Hub (Add > Add project from disk) and press Play: your blue body is in a corner, to play alone.
3. Build the player: **Arena > Build the Player** (or `node unity/demo.mjs player`).
4. In the editor, press **Host** on the panel at the top left. Start `unity/Demo/Builds/Arena/Arena.exe` and press **Join** (`127.0.0.1:5000`): a red body joins. Either side can host, and two of the player can play too.
5. WASD or the arrows move, Space fires. Three hits take a target down for a few seconds, or send a body back to its corner, and give the shooter a point. Crates get pushed around. **Restart** loads the arena again: everything is where it began, and each player gets a body in their corner.

Keys go to the window in front, so one person plays both sides by switching windows. Everything stays on 127.0.0.1. The editor's Play is a debug build and the player a release, and the two play one match: a build's mode is no part of what a match checks that both sides run. If C of a game's own does compute something else in debug, the check of the world every tick finds it.

Edit a script and press Play without building the player again, and the player's Join is refused. So it is after a change to a scene that you didn't save: Play plays the scenes as the editor shows them, and the player has them as saved. Its panel says:

```
Different simulation: the host's game (its simulated code, scenes or settings) is not this machine's. Build both from the same sources.
```

and the editor's Console, once, as a warning: `purr: a join was refused: the joiner's build of the game is not this one`. Build the player again (step 3). The other sentences, and what each one means you do, are in [When a Join is refused](../dev.purrnet.cheetah/Documentation~/refused-join.md).
