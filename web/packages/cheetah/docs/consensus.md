<!-- Written by the framework's docs tool from its shared page consensus.md: edit that page and write it again, not this file. -->

# Playing together with Consensus

In a Consensus room, **every player is a client**. The relay runs the clock and closes each tick with the
same set of inputs for everyone. Each machine predicts its own actions, then corrects its simulation if
the agreed inputs differ. The person who created the room can leave and everyone else can keep playing.

## Turn it on

It's on already: Consensus is the default. On the pages of `npm run dev`, rooms work with nothing set up.

**Before you release the page**, [give it the public key of a free PurrNet project](link-project.md).
Without one, a built page has rooms only while it is published to a [temporary link](share-link.md):

```ts
const sim = await Simulation.load(game, { projectKey: "pk_pub_..." });
```

## Open a room and join it

```ts
Session.open();        // Create a room. Session.room has its code.
Session.join(code);    // Join it, or return to the seat you left.
Session.leave();
```

- Opening a room starts a **new match** in it. What you played alone before isn't kept.
- Your current match keeps running until the room lets you in. If the room can't open, you stay in it and hear why.
- After a lost connection, join with the same code to get your seat back. A restarted game is a new player.
- When the last player leaves on purpose, the room closes at once. After a lost connection it stays for two minutes.
- To end the match for everyone, finish it in simulated code. No player's machine can end it alone, so ending the
  session does nothing here.

- `region: "france"` picks where your rooms open. By default, the region that answers first is used.

## Sending fewer inputs

By default, each page sends an input and reports the match hash every tick. With
`await Simulation.load(game, { changesOnly: true })`, this page follows three rules when it samples input.

1. Send the first input and each change immediately. Repeat the current input each tick until a closed tick
   confirms it or a newer change takes its place.
2. After 60 ticks without sending input, send the current input and repeat it until confirmed or replaced.
   In rooms running at 30 ticks a second or less, refresh after one second instead so the relay
   knows the player is still here. Every input sent resets this timer, including retries and checkpoint sends.
3. At each checkpoint (every 300 ticks), send the current input and match hash once, together when the relay
   accepts batches. A late checkpoint alone causes no retry. A change or idle refresh due at the same time
   shares that send and still needs confirmation. Only the input repeats.

While sending a copy of the world to a joining player, this page sends input every tick. It uses the
arrival times of those inputs to pace the copy. It skips repeats again when the copy finishes or the
relay asks it to wait. Match hashes still go only at checkpoints.

Movement consumed each tick still goes every tick. A moving camera can also change the input every tick.
While idle, ping updates less often. If the connection slows down, a short press can arrive late or be
missed before the client adjusts. A disagreement can go undetected between checkpoints.

## When a room won't open

- **No project**: rooms without one work on the dev server's pages and on a [temporary link](share-link.md) only.
  [Give `Simulation.load` a `projectKey`](link-project.md) and build again. Rooms made with a project and rooms made without one are apart.
- **Unregistered build**: a room takes only builds its project knows. `npm run dev` registers what you play. The first
  time, the room is refused with a link that signs you in to purrnet.dev. Open a room again once you have.
- **`npm run build`** registers what it built. On a build machine, set `PURR_CONSENSUS_PUBLISHER_TOKEN` to the token on
  your project's Relay page.
- **Another build**: everyone in a room runs the same one. Reload the page after you deploy.

## Show the room's region

Everyone in a room can read where it is, whether they opened it or joined it by its code:

```ts
label.textContent = sim.status.region;       // "france"
```

- **After a join it can come a moment later** than the room's code, so read it each frame.
- **It's empty in any other match**: your own while no room is open, a Player Hosted one, a dedicated server's and a replay.

## Late joiners

Someone who joins a match under way has to get its state from somewhere. If another player simply sent theirs, a cheater
could send a changed one. So the late joiner's machine plays the match again from its start, in the background and much
faster than it was played, and gets the right one by itself. In a long match that takes a while. You choose what matters
more:

| Late Joiners | What a late joiner does | Good for |
|---|---|---|
| **Checked**, the default | Plays the match from its start. If that would take longer than the **Late Join Limit**, 20 seconds unless you change it, takes a player's copy instead. If two or more players have the same state, takes that right away | Most games |
| **Always Checked** | Plays the match from its start, however long it takes. Never takes a copy | Competitive games |
| **Never Checked** | Takes a player's copy right away | The fastest joins, among friends |

Each player's own game decides, so a cheater who opens the room can't loosen it for the others.

Set it with `purr({ lateJoiners: "always-checked" })` in `vite.config.ts`. Code can change it before a join.

For example, a game can always check its ranked matches, and show how far the join is:

```ts
sim.lateJoiners = "always-checked"; // or as the page loads it: Simulation.load(game, { lateJoiners: "always-checked" })
Session.join(code);

// Each frame: 0 to 1, and 1 once this player is in
bar.value = sim.status.joinProgress;
```

With **Always Checked**, a join can fail, and the player [is told why](who-joins.md#show-why-a-join-failed):

- **The match has gone on too long.** The relay keeps a match's inputs for hours, not forever: about two and a half hours
  for 16 players who aim all the time, and many more with fewer players or with keys alone.
- **Their machine is too slow** to ever catch up with the match.

## Watch a match again

purrnet.dev can play a room's match again, on your project's **Matches** page. It needs the simulation of the build that was
played, which is sent for you when you make a build with your project linked: the match's code and the data it reads,
never your art, view code or source files. One build for any platform is enough. A match you play while developing can't
be watched until you make a build of the same simulation. If its code was changed while it ran, it plays up to the change.

If the file can't be sent, a warning says why, and your build is still made. Build again to send it.

## When a player's Wi-Fi stalls

A room doesn't wait for a late input, so each player's inputs are sent early enough to arrive in time. On a connection
that stalls now and then, as Wi-Fi often does, they are sent earlier still. Everything that player does then reaches the
others later, not only what was caught in a stall. With 90 ms stalls twice a second, that's about 80 ms later, and about
1 input in 100 is too late instead of 1 in 6. It goes back down once the stalls end. There is no setting for it.

The ping doesn't show this, since it leaves out the time an input waits at the relay. If a player looks late to everyone
while their ping is low, try a cable, or turn off what makes the Wi-Fi stall, such as AirDrop on a Mac.

A player the relay hears nothing from for the game's [timeout](settings.md), 5 seconds unless you change it, leaves the
match. They're back in it as soon as it hears them again: [When a player's game freezes](network.md#when-a-players-game-freezes).

## What a room takes

- 2 to 64 players, at 1 to 120 ticks a second. Once every seat has had a player, somebody new gets the seat of the one
  who left longest ago ([When a player number is reused](who-joins.md#when-a-player-number-is-reused)).
- Up to 254 bytes of input from each player every tick.
- Players up to about 400 ms from the room's region. Farther away, their inputs come too late to count: they move on
  their own screen and are put back. The machine it happens on warns about it. Pick a region near all the players.
- Nothing that needs a host: [hiding state](visibility.md), [endless worlds](chunks.md),
  [hitting what a player saw](physics.md#hitting-what-a-player-saw) and
  [your own check of who joins](who-joins.md) need a Player Hosted game or a dedicated server.
- No [native functions](native-functions.md) while the match starts.
- C of your own (`extern` functions) that both the match and your frames call has to be thread safe. Whoever joins
  late runs the ticks they missed on another thread, so their game doesn't stutter.
- Every player's machine has the whole match, so a changed game could read what another player should not see.

A game that asks for more hears which limit it met when it opens a room.

While you're in a room, a change you save waits until you leave it. The match you're in plays on.
