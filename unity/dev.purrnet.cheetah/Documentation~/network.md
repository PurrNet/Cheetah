<!-- Written by the framework's docs tool from its shared page network.md: edit that page and write it again, not this file. -->

# Where a match is played

## A player-hosted game with NetworkManager

This is the setup [with PurrNet Lion](index.md#cheetah-and-lion). Keep your Lion lobby and transport: Cheetah uses the
connection of the scene's `NetworkManager`.
If your menu starts and stops the connection, each button calls the corresponding method below.
For a new project, follow the [two-player setup](getting-started.md#3-set-up-the-scene).

```csharp
networkManager.StartHost();    // Host button on the first machine
networkManager.StartClient();  // Join button on the second machine
networkManager.StopClient();   // Leave button on the client
```

- **The match starts when the connection does.** The server starts the match, and each client joins once Lion
  assigns its player ID. With the standard editor start flags, pressing Play starts the host automatically. With none,
  nothing starts until your code calls the `NetworkManager`.
- **`StartServer()` runs the match with no player on that machine.** `StartHost()` runs it and plays in it.
- **Leave with `StopClient()`.** Calling `Session.Leave()` while Lion is connected makes the client join again.
- **Players keep their Lion IDs.** You can compare a simulated object's `owner` directly with
  `networkManager.localPlayer` in a view. Your `NetworkIdentity` objects, RPCs and SyncVars share the connection.

## Consensus on PurrTransport

With **Hosting Mode → Consensus**, `NetworkManager.StartHost()` creates the room and joins as a client.
Everyone plays as a client, and the creator can leave. [Run the two-player race](consensus.md)
to try the setup, join and reconnect. A built game needs a linked project for it.

## Standalone with Session

With no manager or transport in the scene, Cheetah handles the connection. `Session.Open()` gives a room code and
`Session.Join(code)` joins it from anywhere. In the editor that needs no account, linked project or setting, and neither
does a web build published to a [temporary link](share-link.md). Any other build needs a linked project, which is free.
For a [native dedicated server](#dedicated-servers), connect directly with `Session.Connect`.

### Hosting Mode

**Hosting Mode** says who runs the match. Set it for the whole project on the PurrRunner's Inspector, or in **Project
Settings → PurrNet Cheetah**. One runner can have a mode of its own under **Advanced**.

| Mode | Who runs the match | Needs a linked project |
|---|---|---|
| [**Consensus**](consensus.md#without-a-networkmanager), the default | No player: it goes on when any of them leaves. `Session.Open()` starts a new match in the room | In a build. The editor and a [temporary link](share-link.md) have rooms without one |
| **Player Hosted** | The player who opened it. `Session.Open()` opens the match they're playing, or starts one | Before you release. Until then rooms are on the shared test relay |
| **Dedicated Server** | [A server you deploy](#dedicated-servers), which players join with `Session.Connect` | No |
| **Single Player** | This machine alone, with no network. `Session.Start()` starts the match, and `Session.Open()` and the joins say to change the mode | No |

Pick **Player Hosted** or **Dedicated Server** for a game that needs a host: one that [checks who joins](who-joins.md),
[hides state](visibility.md) or has [endless worlds](chunks.md). `Session.Open()` says so where a game does.

### What starts a match

A match starts when something starts it: the runner's start flags, or your code.

- **Start flags** start one as the scene loads. Add a runner with **GameObject > PurrNet Cheetah > Runner**, or the
  PurrRunner component.
- **Your code** calls `Session.Start()` for a match of this machine's own, `Session.Open()` for one others can join, or
  `Session.Join(code)`.

With both flags on **None**, or no runner in the scene, pressing Play starts no match, and no player is spawned. Do that
for a game whose menu or lobby decides. `Session.Leave()` leaves you in no match, until your code starts another.

**Start Server Flags** and **Start Client Flags** have the names and defaults of a NetworkManager's:

| Flag | Where it applies |
|---|---|
| **Editor** | The editor, when you press Play |
| **Clone** | Another editor on a copy of the project (ParrelSync, Multiplayer Play Mode) |
| **Client Build** | A built player with a window |
| **Server Build** | A server build, or a built player run with `-batchmode` |

**Start Server Flags** starts with Editor and Server Build, **Start Client Flags** with Editor, Clone and Client Build.
What they do depends on the mode:

| Mode | Start Server Flags | Start Client Flags |
|---|---|---|
| **Player Hosted** | Hosts the match. With the client flag too it plays in it, and without it the match has no player of this machine's | Joins the match on this computer, or in your test room |
| **Dedicated Server** | In the editor, builds your server and runs it while you play | Joins the server at **Address** and **Port** |
| **Consensus** and **Single Player** | One setting, **Auto Start**, as nobody hosts: opens or joins your test room, or starts a match of its own | The same |

A match with no player of this machine's waits for the first player who joins before its first tick, as on a dedicated
server.

So with Player Hosted the editor hosts, and clones and built players join it: press Play, start a built player on the
same computer, and it is in the editor's match. This goes straight between the two, not through the relay: a game that
hosts listens on port 5000, and one that joins connects to this computer at that port. Another computer or port is set
from code, `PurrRunner.address` and `PurrRunner.port`, before the runner is enabled.

`Session.Open`, `Session.Join` and `Session.Connect` work whatever the flags say. Where Lion's NetworkManager carries
the match, its own start flags apply and the runner's are not used.

If a scene with simulated objects has no runner, Cheetah makes one as you play, with no flags. Select it and press
**Add Runner to Scene** to have one in the scene when you stop.

### Your test room

Games started by the flags meet in your own **test room**, with nothing to set:

- your editor, its clones and builds you run on the same computer;
- a **development build** you made, on any device: it finds the editor of the computer that built it.
  Phone and web builds have to be [development builds](dev.md#which-builds-have-dev-code) for this, even on the same
  computer.

A teammate's editor has a test room of its own, so you can both press Play without ending up in one match. To play with
them, copy the **Join Code** from the runner while you play (like `K7QF2M`) and send it. They press **Leave** (or
**Stop Hosting**) on their runner, paste it in **Join Code** and press **Join**. `Session.Join("K7QF2M")` does the same from a game's menu. Both of
you need the same version of the game.

- **Player Hosted**: a game that joins looks on this computer first, then for the test room on PurrNet's relay.
- **Consensus**: whoever starts first opens the room, and the others join it, in any order. If it is running another
  build of the game, yours meets in a room of its own and the Console says to rebuild. The match starts once the room
  is open, usually in about a second. If it can't open, you play alone and the Console says why. To test alone with no
  room, set **Hosting Mode** to **Single Player**.

Clear the flags before you release, so that your menu decides: `Session.Open()` then gives each match a room code of its
own. A release build with them on tests by itself, in a room for the device it runs on.

**Multiplayer Play Mode**: turn on a player in Unity's window and press Play. With the default flags it joins the main editor's match. Virtual
players play the main editor's build, so there is nothing to build in them. If one shows an error about a missing
build, press **Build now** in the main editor's **Project Settings → PurrNet Cheetah**.
In the Unity 7000.0 alpha, virtual players can stop the project's scripts from compiling, with an error that a
`.gen.csproj` could not be loaded. That is Unity's own bug: close the editors and delete `Library/VP`.

The runner's Inspector says what pressing Play does in this editor, a clone's own too. While
it plays, it and the editor's toolbar say whether you host, joined, are alone or are in no match, and have buttons to
start, host, join and leave. On the runner, unfold **Players** for who is in the match and the objects each one owns, and **Statistics** for
the tick, ping and bandwidth. An object of the match shows its **Owner** and **Entity ID** under its name. For ping,
bandwidth and desyncs on the screen, add the [**Cheetah Statistics**](#ping-and-bandwidth) component.

## Starting, opening and joining a match

`Session` starts a match of this machine's own, starts one that others can join, joins theirs and leaves. In a match of
your own already, opening lets others into that one. These are plain calls, made from a menu's buttons:

```csharp
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.UI;

public class Lobby : MonoBehaviour
{
    public Text room;

    public void Host() => Session.Open();                  // others can join, by the room code shown below
    public void JoinRoom(string code) => Session.Join(code);       // join the match with that code
    public void Direct(string address) => Session.Connect(address); // join a machine at that address, like "192.168.1.20"
    public void Leave() => Session.Leave();                // leave it
    public void Alone() => Session.Start();                // a match of this machine's own

    void OnEnable()
    {
        Session.RoomChanged += Show;
        Show(PurrRunner.current != null ? PurrRunner.current.room : "");   // it may be in a room already
    }

    void OnDisable() => Session.RoomChanged -= Show;

    void Show(string code) => room.text = code;            // what others join with
}
```

The room is empty until the match is open: show it as it changes, not on the line after the call. Or await the call, below.

`PurrRunner.current.room` is the room in plain C#, and `PurrRunner.current.roomRegion` is
[where a Consensus room is](consensus.md#show-the-rooms-region). A `[View]` method or an `[On<T>, Local]` handler reads
them as `Session.room` and `Session.region`. The package's **Host and Join** sample (Package Manager > PurrNet Cheetah >
Samples) is a menu of these calls.

### Know how a join went

Joining takes a moment, and can fail. To know how it went, await it. The result says whether this machine is in the match,
and why not in words you can show the player. Opening a match works the same way: it is done once others can join.

```csharp
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;

public class JoinMenu : MonoBehaviour
{
    public InputField code;
    public Text line;

    public async void Join()
    {
        line.text = "Joining...";
        var result = await Session.JoinAsync(code.text);
        if (!result.ok) line.text = result.message;      // "No room with the code K7QF2M is running..."
    }

    public async void Host()
    {
        line.text = "Opening a room...";
        var result = await Session.OpenAsync();
        line.text = result.ok ? "Room: " + result.room : result.message;
    }
}
```

| C# | GDScript, TypeScript | In the result |
|---|---|---|
| `result.ok` (Godot: `result.Ok`) | `result.ok` | `true` once this machine is in the match, or once others can join the one it opened |
| `result.message` (`result.Message`) | `result.message` | Why it failed, in words to show the player |
| `result.reason` (`result.Reason`) | `result.reason` | Why it failed, [as one of these](who-joins.md#show-why-a-join-failed), for code that acts on it |
| `result.room` (`result.Room`) | `result.room` | The code others join the match with. Empty for a match without one |

- **A failed join is a result, not an exception.** So is a code with a typing mistake, or an empty one.
- **The last call wins.** If the player presses **Join** again before the first one is done, the first ends with the
  reason `Left`.

- **`Session.ConnectAsync(address)`** is the same for an address, and `Session.OpenAsync(7777)` for a port. A match on a port
  can be open without a room code: `result.room` is empty then, and `result.message` says why.
- **From a menu scene**, name the level: `await Session.JoinAsync(code, scene: "Race")`. The menu stays if it fails
  ([A menu before the match](scenes.md#a-menu-before-the-match)).
- **From the match's own scene**, a join that works keeps the scene, and the menu in it. If the host is in another scene,
  that one is loaded and the menu goes: check that it's still there (`if (this == null) return;`) before you write in it,
  or keep it with `DontDestroyOnLoad`.

### Show who is in the match

A plain script, such as a menu's, isn't simulated, so it can't hear the match's events. `Session` tells it when someone comes
or goes, and lists who is there:

```csharp
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;

public class PlayerList : MonoBehaviour
{
    public Text line;

    void OnEnable()
    {
        Session.Connected += Count;
        Session.PlayerJoined += Joined;
        Session.PlayerLeft += Left;
        Count();
    }

    void OnDisable()
    {
        Session.Connected -= Count;
        Session.PlayerJoined -= Joined;
        Session.PlayerLeft -= Left;
    }

    void Count() => line.text = $"{Session.players.Count} playing";
    void Joined(PlayerID player) => line.text = $"Player {player} joined, {Session.players.Count} playing";
    void Left(PlayerID player) => line.text = $"Player {player} left, {Session.players.Count} playing";
}
```

| C# | GDScript | TypeScript | When |
|---|---|---|---|
| `Session.Connected` | `Session.connected` | `Session.onConnected(f)` | This machine is in a match, one of its own too. Everyone there is in the list already |
| `Session.PlayerJoined` | `Session.player_joined` | `Session.onPlayerJoined(f)` | Another player joined, after this machine |
| `Session.PlayerLeft` | `Session.player_left` | `Session.onPlayerLeft(f)` | Another player left |
| `Session.RoomChanged` | `Session.room_changed` | `Session.onRoomChanged(f)` | The room's code came, or is empty as nobody can join any more |
| `Session.HostChanged` | `Session.host_changed` | `Session.onHostChanged(f)` | The host left, and another player's machine runs the match: `true` if it is this one |
| `Session.Disconnected` | `Session.disconnected` | `Session.onDisconnected(f)` | This machine left the match, was removed or couldn't join, and [why](who-joins.md#show-why-a-join-failed) |
| `Session.players` (Godot: `Session.Players`) | `Session.players` | `Session.players` | The players in the match, this machine's too. Empty when it is in none |

- **A player is told once the host has them**, so nobody is listed and taken back a moment later.
- **A Consensus room has no host**, so nothing says that its host changed.
- **In simulated code**, use the match's own events: [Events](events.md).

The host also decides who stays:

| C# | GDScript | TypeScript | What it does |
|---|---|---|---|
| `Session.Kick(player, message)` | `Session.kick(player, message)` | `Session.kick(player, message)` | Removes a player. They hear `Kicked` and your message |
| `Session.KickAll(message)` | `Session.kick_all(message)` | `Session.kickAll(message)` | Removes every player on another machine |
| `Session.Ban(player, message)` | `Session.ban(player, message)` | `Session.ban(player, message)` | Removes a player and keeps them out for the rest of the match |
| `Session.Unban(player)` | `Session.unban(player)` | `Session.unban(player)` | Lets a banned player join again |
| `Session.Close()` | `Session.close()` | `Session.close()` | Nobody new joins. Players already in it stay |
| `Session.End()` | `Session.end()` | `Session.end()` | Ends the match for everyone |

Only the machine that runs the match can do these. Anywhere else, in a Consensus room, or for a player who isn't in the match,
the call does nothing and says why.

The Console has a warning, like `Session.Kick: another machine runs this match, so this does nothing.`

A machine that leaves a match, is removed from one or can't join one hears why: see
[Show why a join failed](who-joins.md#show-why-a-join-failed).

## Ping and bandwidth

`PurrRunner.current.ping` is the round trip to the host in milliseconds. It is 0 on the host and in a match played alone.

```csharp
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.UI;

public class PingLabel : MonoBehaviour
{
    public Text label;

    void Update()
    {
        var runner = PurrRunner.current;                       // null while no match runs
        if (runner != null) label.text = $"{runner.ping} ms";
    }
}
```

To see it on the screen with no code, add **Cheetah Statistics** (**Add Component > PurrNet Cheetah**) to an object of the
scene. It also shows upload, download, ticks simulated again and desyncs. For your own UI, set its **Placement** to
**None** and read `ping`, `upload`, `download`, `resimulated` and `desyncs` from it.

It works with Lion in the project too. Lion's own `StatisticsManager` measures the connection of a `NetworkManager`, so
it shows nothing for a match in Cheetah's own rooms.

## Reading the runner's network status

In plain C# or a [Play Mode test](testing.md), read `PurrRunner.current.status` once per sample.
`Running` tells you the game started. Check `State` for the connection and take a fresh sample
after yielding a frame to see whether the server has confirmed more ticks.

```csharp
var runner = PurrRunner.current;
if (runner == null || !runner.running || runner.state != PurrSessionState.Connected) return;
var status = runner.status;
label.text = $"Player {status.player}  {status.pingMs} ms  " +
             $"Verified {status.verifiedTick}  Predicted {status.predictedTick}";
```

These are fields of `PurrEmbedStatus` in `PurrNet.Cheetah.Unity`.

| Field | What it measures |
|---|---|
| `player` | This machine's match player number, zero if unassigned |
| `server`, `open` | Nonzero when this machine runs the server and when the match accepts joins, respectively. Solo play has `server != 0` and `open == 0` |
| `verifiedTick`, `predictedTick` | Ticks confirmed by the server and ticks run locally including prediction |
| `joinProgress` | How far this machine is on its way into the match, 0 to 1: 1 once it's in |
| `delayTicks`, `pingMs` | Local input delay in ticks and network round trip in milliseconds |
| `sentBytes`, `receivedBytes` | Bytes sent and received by the session |
| `againTicks` | Predicted ticks run again after a correction or wrong guess |
| `repairs` | Corrections applied to this player's visible part of the world |
| `worldResends` | Replacement worlds after the initial one, excluding those counted in `resyncs` |
| `resyncs` | Recoveries after a confirmed tick disagreed with the server in a full-world match |

In a [match with hidden state](visibility.md#predicting-without-a-secret), `resyncs` stays zero.
If a peer stalls, compare successive `verifiedTick` and `worldResends` samples. A rise in `repairs`
alone can be normal. For a refused join, read `(PurrDisconnect)status.reason` and `runner.message`.

## How many can play

**Project Settings > PurrNet Cheetah > Match > Max players**, or `[assembly: Settings(maxPlayers = 8)]` once in any
script. 16 unless you set it.

Every machine in a match needs a build with the same number. The game's other settings are in
[A game's settings](settings.md).

## Rooms on PurrNet's relay

Call `Session.Open()` with the default transport to open a room on PurrNet's relay.

A player anywhere can join with the room code. Nobody needs to forward a port. The match goes through the relay, so
players don't see each other's IP address. They reach it over WebRTC, or over a secure WebSocket where a network blocks
WebRTC.

Until you [link your PurrNet project](link-project.md), Player Hosted rooms are on PurrNet's shared test relay, which is
not for a released game.

Link it in **Project Settings > PurrNet Cheetah**. The Console reminds you when a room opens on the test relay.

If the room can't open, `PurrRunner.current.message` and the Console say why and what to do. While this machine's port
is open, the match goes on, and a new match tries for a room again.

`Session.Open()` also listens on port 7777 (except on the web): a machine on the same network, or a player on this one,
joins it directly with `Session.Connect("192.168.1.20")` (`"127.0.0.1"`), with no relay between them.

- **If another program has the port you give**, players can still join by the room's code. The answer to the call and a
  warning say so.

### Choose the code

A room gets a random code. Give one of your own to open the room players already know about, for example a tournament's:

```csharp
Session.Open(code: "FRXDAY");
```

- A code has 6 characters: letters and digits, without `I`, `O`, `0` or `1`. Capitals don't matter.
- **Another room can have the code already**: the open fails with `Another room already has the code FRXDAY`. Try another
  code, or open without one for a random code. A code is free again once its room has closed.
- **A chosen code is easier to guess than a random one**, and anyone who has it can join. Don't build it from something
  public, like a player's name. To decide who comes in, use a Player Hosted room and
  [check who joins](who-joins.md). A Consensus room has no host to run that check.
- It's for rooms on PurrNet's relay. On your own network, matches have that network's names.

With [PurrNet Lion's](index.md#cheetah-and-lion) **Purr Transport** and no `NetworkManager`, the code is the room's
name: up to 63 letters, digits, spaces and symbols, like `Session.Open(code: "Friday Night")`. There, players join with
the exact name, capitals included.

## Your own network, no relay

Ports and IP addresses are for a local network and for your own servers. To play over the internet, use
[a room code](#rooms-on-purrnets-relay).

With no transport in the scene, call `Session.Open(9000)` on the host and
`Session.Connect("192.168.1.20", 9000)` on the client, using the host's address. This works with Cheetah alone.

If you have PurrNet Lion installed, you can also use its **UDP Transport** without a `NetworkManager`.

1. Add the **UDP Transport** component to a GameObject of the scene.
2. The same calls: `Session.Open()` listens on the transport's **Server Port** (5000 as Lion ships it;
   `Session.Open(9000)` on another), and the room is this machine's address on its network, `192.168.1.20:5000`.
3. Another machine joins with that address: `Session.Join("192.168.1.20:5000")`, or a name (`host.example`), or an
   address with no port for the transport's own.

Nothing else is wired: as the game starts, the runner finds the transport and carries the match on it. Until the
game opens or joins a match nothing listens.

- **On one machine**, a built player joins the editor (or another player) at `127.0.0.1` and the host's port. With
  no transport in the scene, `Session.Open(port)` listens on that port by itself and `Session.Connect("127.0.0.1",
  port)` joins it: a test can host in the editor and start a player with `-batchmode -nographics` that joins
  ([Two machines, headless](testing.md#two-machines-headless)). An editor script that adds the UDP Transport names its type
  `PurrNet.Transports.UDPTransport`.
- **What went wrong** (a port another program has, nothing answering at the address, a host that is full) is
  `PurrRunner.current.message`, in words that say what to do, and a menu hears it as `Session.Disconnected`.

On the internet, a host behind a router forwards the port (UDP) and gives its public address out by hand: a machine
doesn't know its own.

## The same build on both sides

A match is joined only by a build of the same scripts and scenes: after a change, build the game again. A join that is
refused says why ([When a join is refused](refused-join.md)).

## Joining late

Someone who joins in the middle gets the match as it is at once. Events that happened before they came don't run again
on their machine, so draw what lasts (an open door) from a field, not from an event.

## Returning players and level changes

Keep inventory and the current level in simulated state. A local scene change affects only that machine.

For example, `SceneManager.LoadScene` in a plain Unity menu loads a local scene. The same call in a simulated
command changes the match's scene on every machine at the end of the tick. See [changing levels](scene-loads.md).

A new account can receive a departed player's number. Clear personal state on leave and verify the
account before restoring saved progress. See [when a player number is reused](who-joins.md#when-a-player-number-is-reused).

## When the host leaves

The match ends for everyone, and each player hears `ServerLeft`, unless host migration is on. Then another player's
machine becomes the host and continues from its last verified world. Players who stay keep their player numbers.
The match receives `PlayerLeft` for the departed host. See [recovering a player](who-joins.md) for what happens
when a guest or the original host comes back.

A clean departure or a disconnect reported by the transport can start the handover immediately.
If the host simply goes silent, connected guests wait for the [timeout](settings.md) (five seconds unless you
change it) after the last message before starting the handover. Reconnecting to the new host takes additional time.

**Project Settings > PurrNet Cheetah > Match > Host migration**, or `[assembly: Settings(hostMigration = true)]` once in
any script. It works in relay rooms, on a `NetworkManager` or a UDP Transport whose
players can reach each other (one network, or the port forwarded), and not for a machine joined with
`Session.Connect`. On a `NetworkManager`, the new host's manager starts as a host by itself and the others' reconnect
to it: your game calls nothing.

No player holds the whole world in a game that hides state from players, so host migration doesn't go with
[Visibility](visibility.md) or [chunks](chunks.md).

## When a player's game freezes

Loading a level, compiling shaders or building models can lock the game for seconds. While it's locked it sends
nothing and hears nothing. How long the others wait is the game's [timeout](settings.md), 5 seconds unless you change it.
What a longer freeze does depends on who runs the match:

| Freeze longer than the timeout | In a [Consensus room](consensus.md) | In a match a player hosts |
|---|---|---|
| A guest | Leaves the match for everyone. They're back by themselves as the same player when their game goes on | The host drops them |
| The host | Nobody hosts: like any other player | The guests lose the match, or move to a new host with host migration |

In a Consensus room, the timeout is that of whoever opened the room. The match gets `PlayerLeft` for the frozen player, and
`PlayerJoined` with `e.rejoined` true when they're back, so [their character can wait for them](events.md#a-player-who-comes-back).
A player whose connection is lost for that long leaves too: joining with the same code gives them their seat back. Pausing
the game in the editor or stopping at a breakpoint is a freeze as well. After two more minutes the room lets them go, and
they have to join again. A player who is alone in the match is never dropped.

In a Player Hosted match on PurrNet, its transport's timeout is used instead. A frozen player stays in the match for as long as the
transport keeps them connected, and catches up.

After a freeze longer than the timeout in a match with others, that machine logs a warning with how long it lasted. If a
player times out, look for that warning on both machines before you suspect the network or the relay. Shorter
freezes drop nobody, but the player still sees a hitch.

To avoid it, do the heavy work behind a loading screen, **before** you open or join a match.

## Dedicated servers

A dedicated server runs the match with no engine and no player in it, where players reach it.

The server runs without Unity or Lion. Clients connect directly with `Session.Connect` even if their
project has a `NetworkManager` waiting to start.

Build it with **Tools > PurrNet Cheetah > Build Dedicated Server...**. Choose whether **Built players (release)** or
**The editor's Play (debug)** join it: the other is refused. "Runs on" Linux builds a Linux server on any system. Or
in batch mode:

```powershell
Unity.exe -batchmode -nographics -quit -projectPath <path> `
  -executeMethod PurrNet.Cheetah.Editor.PurrServerBuild.Batch `
  -purr-server-out <path/to/server> [-purr-server-debug] [-purr-server-linux]
```

The server ticks at the **Tick Rate** of your build's scenes ([The tick rate](settings.md#the-tick-rate)). Start it with
`--tick-rate <n>` to run at another.

If your build tool can only run a static editor method, put the call in an editor script. For a
Windows release server, call
`PurrNet.Cheetah.Editor.PurrServerBuild.Build("Builds/Server/Game", true, false, out var error)`.
The booleans select a release build and a Linux target, respectively. If the call returns false,
log `error` and exit the batch with a nonzero code.

To test with a server as you make the game, set **Hosting Mode** to **Dedicated Server** and press Play: with **Editor**
in **Start Server Flags** the editor builds the server and runs it on this computer while you play, and with **Editor**
in **Start Client Flags** the game joins it. Built players join it too, by their Client Build flag. It starts with the
scenes open in the editor, and starts over as the game's code changes. If it stops, the Console says why.

For a test of a built server, start it with `--port 7777 --anonymous --udp-only --frames 200000` for
a game without an authenticator. Start one built player with `-batchmode -nographics` and have it
call `Session.Connect("127.0.0.1/0", 7777)` once. Wait for a nonempty `PurrRunner.current.room`
and pass that **exact string** to the second player's `Session.Connect(room, 7777)`. Sending
`/0` again creates another match. Give each wait a deadline and check that each player sees the
other's input. The frame limit counts server updates, so use a separate wall-clock deadline too.

A Linux server can be built on any system. It runs on Ubuntu 20.04, Debian 11 and newer with nothing to install.
After copying it there from Windows, run `chmod +x` on it once.

Start the built executable with `--port <n>`, `--anonymous` (anyone may make and join matches; a game with an
[authenticator](who-joins.md) asks that instead, and needs no `--anonymous`) and `--udp-only` (direct UDP, without a
room on the relay). `--help` lists the rest.

**For one match everybody joins**, start it with `--one-match`: the first player who connects starts the match, and the
others join it, all by the server's address or room alone, with no `/0`.

Without that, a server runs many matches. The first player asks it for one with `/0`, and the others join that match by
the room it names:

```csharp
using PurrNet.Cheetah;
using UnityEngine;

public class ServerLobby : MonoBehaviour
{
    public void First() => Session.Connect("203.0.113.5/0", 7777);   // /0 makes a match. PurrRunner.current.room then names it
    public void Others(string room) => Session.Connect(room, 7777);  // the others, with that name
}
```

A join without `/<match>` gets no match, unless the server runs with `--one-match`.

`--connect 203.0.113.5:7777/0` on `PurrRunner.arguments` does the same as the first call.
