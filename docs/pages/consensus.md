---
title: Playing together with Consensus
features: [networking-purrlay]
---

In a Consensus room, **every player is a client**. The relay runs the clock and closes each tick with the
same set of inputs for everyone. Each machine predicts its own actions, then corrects its simulation if
the agreed inputs differ. The person who created the room can leave and everyone else can keep playing.

:::godot godot-csharp
## Turn it on

It's on already: Consensus is the default. While you play from the editor, rooms work with nothing set up.

**Before you export**, [link a PurrNet project](link-project.md) at the top of the **Cheetah** panel, at the bottom of the
editor: a new free one, or one you already have. Without one, an exported game can't open or join rooms.

If your project was set to **Player Hosted**, change **Project Settings > Cheetah > Hosting Mode** to **Consensus**.
:::

:::web
## Turn it on

It's on already: Consensus is the default. On the pages of `npm run dev`, rooms work with nothing set up.

**Before you release the page**, [give it the public key of a free PurrNet project](link-project.md).
Without one, a built page has rooms only while it is published to a [temporary link](share-link.md):

```ts web fragment
const sim = await Simulation.load(game, { projectKey: "pk_pub_..." });
```
:::

:::godot godot-csharp web
## Open a room and join it

```gdscript godot fragment
Session.open()        # Create a room. Session.room has its code.
Session.join(code)    # Join it, or return to the seat you left.
Session.leave()
```

```csharp godot-csharp fragment
Session.Open();        // Create a room. Session.Room has its code.
Session.Join(code);    // Join it, or return to the seat you left.
Session.Leave();
```

```ts web fragment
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
:::

:::godot godot-csharp
- **Region** is beside Hosting Mode. Leave it empty for the region that answers first.
- Opening with a port, such as 7777, is always Player Hosted.
:::

:::web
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
:::

:::unity
## Race a second player

Use a **fresh Unity 6 project** with Unity UI installed. The sample plays at 60 Hz (its
NetworkManager's **Tick Rate**) with two players.

1. In **Window → Package Manager → + → Install package from git URL**, install
   `https://github.com/PurrNet/Cheetah-Unity.git`. The sample uses the transport of
   [PurrNet Lion](index.md#cheetah-and-lion). If you don't have Lion **1.27.0-beta.13** or newer (the package is
   called **PurrNet**), use the same menu to install
   `https://github.com/PurrNet/PurrNet.git?path=/Assets/PurrNet#v1.27.0-beta.13`.
   Use a Cheetah release that includes **Consensus Sprint**.
2. In Package Manager, select **PurrNet Cheetah → Samples → Consensus Sprint → Import**.
   Open `ConsensusSprint.unity`. On **NetworkManager**, check **Purr Transport → Hosting Mode →
   Consensus**. **Region** starts at `france`. You can choose another, or **Auto (best region)**, before creating a room.
   Leave **Advanced → Master Server** at `https://purrtransport.purrservers.com/`.
3. In the transport Inspector, choose **Install PurrServices & link** and follow the sign-in prompt
   to create a project. With PurrServices installed, you can choose an existing project in
   **Tools → PurrNet → PurrServices**. Check **Player Builds**. If the Editor override is enabled,
   link the same project there.
4. In **File → Build Profiles**, make this the only enabled scene. Build a player and run two copies
   of that same build. In the first window click **Create**. In the second, replace the room code
   with the first window's code and click **Join**. You can also play from two copies of the project
   in the Editor with the same project link.
5. Tap **Sprint** in each window. Both scores should move on both screens. Try **Leave** before
   finishing, then **Join** from that same window without changing the code. Your lane and steps return.
   First to ten wins. Pick a fresh code for the next race.

## Use it in your game

A room runs at the tick rate of the machine that creates it, its NetworkManager's **Tick Rate**, up to 120, and
everyone who joins runs at the room's ([The tick rate](settings.md#the-tick-rate)). For the most players, use your
game's existing settings or declare them once, above your classes. For a two-player game:

```csharp unity
using PurrNet.Cheetah;

[assembly: Settings(maxPlayers = 2)]
```

Put a **NetworkManager** with **PurrTransport** in your simulated scene. Assign its network rules
and transport. Set both automatic start flags to **None** if a menu starts play. New transports
with Cheetah installed choose Consensus. On existing components, select it explicitly.

A new PurrTransport has **Local Discovery** checked, so testing on your own machine needs no room
name. **Region** can stay on **Auto (best region)**: the creator's nearest region is used. These are ordinary menu callbacks, one start call per machine.

```csharp unity fragment
networkManager.StartHost();    // Create a new room and enter as a client.

// In the other instance
networkManager.StartClient();  // Join the room this machine hosts, or reclaim this player's seat.
```

The room starts in the scenes loaded where `StartHost()` was called, and everyone who joins gets those. From a menu, call
`networkManager.StartHost(); SceneManager.LoadScene("Race");`, with the NetworkManager kept across scenes.

Each `StartHost()` makes up a new room, and `StartClient()` joins the one this machine hosts now. A
client started first waits up to a minute for it. A build looks for the rooms of the machine that
built it, so your Editor and your builds find each other, on a phone or in a browser too.

To play with someone on another machine, give both players the same room name in the same project.
Setting a name turns Local Discovery off. In the Inspector, uncheck it and fill in **Room Name**.

```csharp unity fragment
transport.roomName = "race";
networkManager.StartHost();

// On the other machine
transport.roomName = "race";
networkManager.StartClient();
```

A PurrTransport saved before Local Discovery keeps its Room Name until you check the box. If the
Inspector shows no **Local Discovery**, update Lion or set room names as above.

In `SprintRace.cs`, the clock is already running when the first player joins. The race waits for both
players before accepting a step. Each `[Command]` uses the caller's `[Sender]` to select the lane, so a
button can't choose another player's score. Store the winner in the [match's result](match-result.md) and call
`Match.Finish()` to end a game. `View(verified: true, ...)` presents the result once the local simulation
has applied the relay's closed tick. Before you grant a rank or a reward, [have your server check the
match](check-match.md).

- Late arrivals appear when the relay has their first input, even when it is neutral. Give objects
  an owner to read that player's keys. Unowned objects read neutral input.
- `networkManager.StopClient()` or `Session.Leave()` leaves just this machine. A disconnected player
  must call `StartClient()` to return. Keep the same manager and process. `Session.End()` has no effect,
  and from a button the Console says so: `Match.Finish()` in simulated code ends the match for everyone.
- When the last player leaves on purpose, the room closes at once and its name is free again. Stopping
  Play Mode and quitting the game count as leaving. A player whose connection was lost can still
  return, so the room they left empty keeps running for up to two minutes, or until the match ends.
- Native players try UDP and browsers try WebRTC. Both can fall back to secure WebSockets.
- Keep **Player Hosted** for games that rely on a player server, server RPCs, server authenticators
  or NetworkIdentity replication. Consensus shares simulated state through the agreed inputs.

## Without a NetworkManager

A game with no NetworkManager can use Consensus through `Session`, and doesn't need PurrNet Lion installed.

It's the default, so there is nothing to turn on, and in the editor there is nothing to set up either.

**Before you build**, [link a PurrNet project](link-project.md) in **Project Settings → PurrNet Cheetah**: **Sign In & Link Free Project**
makes one. Without it, a built game can't open or join rooms, except a web build published to a
[temporary link](share-link.md), which is for trying it with friends.

**Region** is beside **Hosting Mode** there, and a game changes the mode for one runner from code,
`PurrRunner.hostingMode`. If your project was set to **Player Hosted**, change it back there.

```csharp unity fragment
Session.Open();        // Create a room. PurrRunner.current.room has its code.
Session.Join(code);    // Join it, or return to the seat you left.
Session.Leave();
```

- **With no match running**, `Session.Open()` starts one in the room. Call it as the game starts, or in a menu [with the
  level it loads](scenes.md#a-menu-before-the-match). If the room can't open, you play alone and the Console says what to fix.
- **Pressing Play** opens [your test room](network.md#your-test-room) while the runner's start flags are on, so you and a
  second player on this computer meet with no code.
- **While you play**, it starts a **new match** in the room, in the scenes you have loaded. What you played alone isn't
  kept. Your current match runs until the room lets you in, and goes on if the room can't open.
- Everyone who joins gets the room's scenes.
- Leave **Region** empty for the region that answers first.
- The PurrRunner's Inspector shows the linked project. With none, **Sign In & Link Free Project** makes one and
  **Use Existing...** lists yours.
- `Session.Open(7777)` and `Session.Connect(address)` are always Player Hosted.
- After a lost connection, call `Session.Join` with the same code to get your seat back.

These rooms connect the same way: over UDP, or WebRTC in a browser, and over secure WebSockets where neither opens.

## When a room won't open

- **Missing Hosting Mode** — Lion 1.26 still runs Player Hosted games. To use
  Consensus, update Lion as described above. If an earlier beta shows a separate
  **PurrLay URL**, check that it points to `https://purrtransport.purrservers.com/`.

- **Missing project** — rooms without one work only in the editor and in a [temporary link](share-link.md).
  [Link one](link-project.md), then build again. With PurrTransport, check the active Editor and Player Builds links. A public
  `transport.projectKey` override takes precedence. Keep private credentials out of the game.
- **Unregistered build** — sign in as a project member, on the PurrRunner's Inspector or, with Lion
  installed, under **Tools → PurrNet → PurrBackend**.
  Creating a room in Play Mode registers a missing simulation ID. Building a player registers the
  simulation when a scene includes a hosted transport or a PurrRunner uses Consensus. Joining and
  running an exported player cannot register a build.
- **Room name in use** — a project runs one room per name. Join the running room with
  `StartClient()` or set another Room Name. A room closes when its last player leaves. After a crash
  or a lost connection it stays for two minutes. Everyone who opens the scene shares its saved Room
  Name, so teammates testing in one project each need their own, or **Local Discovery**, which
  never uses a name twice.
- **The other machine isn't found** — rooms made with a project linked and rooms made without one are apart. Link the
  same project on both machines, or none on either.
- **No room found** — Local Discovery looks for a host started on this machine, or by a build this
  machine made, in the same project and Hosting Mode. Start the host, or set the host's Room Name
  to join a room hosted elsewhere. With a direct local Master Server address, set Room Name.
- **Join refused** — check the room code and project, rebuild after a simulation or scene change,
  and run the same build on both machines. A restarted app loses its private seat token. A room
  that everyone left has closed. Create it again with `StartHost()`.
:::

:::godot godot-csharp
## When a room won't open

- **No project**: rooms without one work only while you play from the editor. [Link one](link-project.md)
  and export again. Rooms made with a project and rooms made without one are apart.
- **Unregistered build**: a room takes only builds its project knows. Sign in there as a member of the project. Then
  opening a room in Play registers what you play, and an export registers what it carries.
- **Exporting on a build machine**: set `PURR_CONSENSUS_PUBLISHER_TOKEN` to the token on your project's Relay page.
- **Another build**: everyone in a room runs the same one. Export again after you change the simulation.
:::

:::web
## When a room won't open

- **No project**: rooms without one work on the dev server's pages and on a [temporary link](share-link.md) only.
  [Give `Simulation.load` a `projectKey`](link-project.md) and build again. Rooms made with a project and rooms made without one are apart.
- **Unregistered build**: a room takes only builds its project knows. `npm run dev` registers what you play. The first
  time, the room is refused with a link that signs you in to purrnet.dev. Open a room again once you have.
- **`npm run build`** registers what it built. On a build machine, set `PURR_CONSENSUS_PUBLISHER_TOKEN` to the token on
  your project's Relay page.
- **Another build**: everyone in a room runs the same one. Reload the page after you deploy.
:::

## Show the room's region

Everyone in a room can read where it is, whether they opened it or joined it by its code:

```csharp unity
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.UI;

public class RegionLabel : MonoBehaviour
{
    Text label;

    void Awake() => label = GetComponent<Text>();

    void Update()
    {
        var runner = PurrRunner.current;                         // null while no match runs
        label.text = runner != null ? runner.roomRegion : "";    // "france"
    }
}
```

```gdscript godot fragment
label.text = Session.region                  # "france"
```

```csharp godot-csharp fragment
label.Text = Session.Region;                 // "france"
```

```ts web fragment
label.textContent = sim.status.region;       // "france"
```

```cpp unreal fragment
Label->SetText(FText::FromString(Match->GetRegion()));    // "france"
```

:::unreal
In Blueprint it's **Get Region**, on the **Purr Match** subsystem.
:::

:::unity
It's the same with a NetworkManager whose PurrTransport is set to Consensus. A `[View]` method reads it as `Session.region`.
`PurrRunner.region` is the setting for where new rooms open, not where this one is.
:::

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

:::unity
Set it in **Edit > Project Settings > PurrNet Cheetah > Match**, or with `[assembly: Settings(lateJoiners =
LateJoiners.AlwaysChecked)]`. The `PurrRunner` can have its own, which code can change before a join.
:::
:::godot
Set it in **Project Settings > Cheetah**. Code can change it before a join.
:::
:::godot-csharp
Set it with `[assembly: Settings(lateJoiners = LateJoiners.AlwaysChecked)]`, or in **Project Settings > Cheetah** when
the game has no such line. Code can change it before a join.
:::
:::unreal
Set it in **Project Settings > Plugins > PurrNet Cheetah**. Code can change it before a join.
:::
:::web
Set it with `purr({ lateJoiners: "always-checked" })` in `vite.config.ts`. Code can change it before a join.
:::

For example, a game can always check its ranked matches, and show how far the join is:

```csharp unity
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.UI;

public class RankedMenu : MonoBehaviour
{
    public Slider bar;

    public void Join(string code)
    {
        PurrRunner.current.lateJoiners = PurrLateJoiners.AlwaysChecked;
        Session.Join(code);
    }

    // 0 to 1, and 1 once this player is in
    void Update() => bar.value = PurrRunner.current.joinProgress;
}
```

```gdscript godot
extends ProgressBar # With Max Value at 1

func join(code: String) -> void:
	Purr.late_joiners = PurrRunner.LateJoiners.ALWAYS_CHECKED
	Session.join(code)


# 0 to 1, and 1 once this player is in
func _process(_delta: float) -> void:
	value = Session.join_progress
```

```csharp godot-csharp
public partial class RankedMenu : ProgressBar // With Max Value at 1
{
    public void Join(string code)
    {
        Session.LateJoiners = LateJoiners.AlwaysChecked;
        Session.Join(code);
    }

    // 0 to 1, and 1 once this player is in
    public override void _Process(double delta) => Value = Session.JoinProgress;
}
```

```ts web fragment
sim.lateJoiners = "always-checked"; // or as the page loads it: Simulation.load(game, { lateJoiners: "always-checked" })
Session.join(code);

// Each frame: 0 to 1, and 1 once this player is in
bar.value = sim.status.joinProgress;
```

```cpp unreal fragment
UPurrMatch* Match = GetGameInstance()->GetSubsystem<UPurrMatch>(); // Blueprint nodes too
Match->SetLateJoiners(EPurrLateJoiners::AlwaysChecked);
Match->Join(Code);

// Each frame: 0 to 1, and 1 once this player is in
Bar->SetPercent(Match->GetJoinProgress());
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

:::unity
To see it, subtract `verifiedTick` from `predictedTick` in [the runner's status](network.md#reading-the-runners-network-status):
that's how many ticks the player is ahead.
:::

:::godot godot-csharp
To see it, subtract `verified_tick` from `predicted_tick` in `Purr.status`: that's how many ticks the player is ahead.
:::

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

:::unity godot godot-csharp unreal
## Change the code while you play

Save simulated code in the editor while a room plays on, and the change goes into the match. Alone in a room it's in at
once. With others, it's sent to them ([Shared Play](shared-play.md)): each is asked once, and it goes in for everyone at
the same moment, as soon as each machine has built it. Until then the match plays on with the old code, and after ten
seconds the console says who is missing the change.

A new field or asset isn't sent. It goes in once everyone has it, for example from the same commit.

A room keeps the most players it takes, and Early Inputs once it was opened with them on. A change to those waits until
you leave the room, and the console says so.

After a change, joining the room takes the code it runs now. Someone with the older code is told so, and can join once
they have the change. A built game never changes code.
:::

:::unity
## Change a value while you play

Change a simulated field in the Inspector during Play, and it changes for everyone in the room. It works while everyone
in it plays in the editor: see [Values in Play](hints.md#values-in-play).
:::

:::godot godot-csharp
## Change a value while you play

Select a simulated node in the Scene dock's **Remote** tree while the game runs, and change a field of its script in the
Inspector. It changes for everyone in the room: each machine makes the change after the same tick, a moment later.

It works while everyone in the room plays in the editor. Once somebody joins with an exported game, the match's fields are
read only until they leave, and the Inspector says why. They're also read only while you pause the match on your machine.

An exported release game can't join a room where values were changed, and says why. purrnet.dev can't
[check](check-match.md) such a match.
:::

:::unreal
## Change a value while you play

Change a simulated Actor's variable in Details during Play, and it changes for everyone in the room: each machine makes
the change after the same tick, a moment later, and the variable's `ON_CHANGED` functions run.

It works while everyone in the room plays in the editor. Once somebody joins with a packaged game, the values are gray
until they leave, and **In the Match** in Details says why. They're also gray while you pause the match on your machine.

A packaged game can't join a room where values were changed, and says why. purrnet.dev can't [check](check-match.md)
such a match.
:::

:::web
While you're in a room, a change you save waits until you leave it. The match you're in plays on.
:::
