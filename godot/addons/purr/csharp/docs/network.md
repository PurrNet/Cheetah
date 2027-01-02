<!-- Written by the framework's docs tool from its shared page network.md: edit that page and write it again, not this file. -->

# Where a match is played

## Hosting Mode

**Hosting Mode** says who runs the match:

| Mode | Who runs the match |
|---|---|
| [**Consensus**](consensus.md), the default | No player: every player is a client, and the match goes on when whoever opened it leaves |
| **Player Hosted** | The player who opened it |
| **Dedicated Server** | [A server you deploy](#dedicated-servers), which players join by its address |
| **Single Player** | This machine alone, with no network. Opening or joining a match says to change the mode |

Pick **Player Hosted** or **Dedicated Server** for a game that needs a host: one that [checks who joins](who-joins.md),
[hides state](visibility.md) or has [endless worlds](chunks.md).

Set it in **Project Settings > Cheetah > Hosting Mode**.

## What starts a match

A match starts when something starts it: the project's start flags, or your code. With no flag set, pressing Play starts
no match, and no player is spawned: clear them for a game whose menu decides. Leaving a match leaves you in none, until
your code starts another.

The flags are in **Project Settings > Cheetah > Testing**:

| Flag | Where it applies |
|---|---|
| **Editor** | A game you run from the editor |
| **Client Build** | An exported game with a window |
| **Server Build** | An exported game run with `--headless`, or exported as a dedicated server |

**Start Server Flags** starts with Editor and Server Build, **Start Client Flags** with Editor and Client Build. What they
do depends on the mode:

| Mode | Start Server Flags | Start Client Flags |
|---|---|---|
| **Player Hosted** | Hosts the match, or joins the one another game on this computer hosts. With the client flag too it plays in it, and without it the match has no player of this machine's | Joins that match |
| **Dedicated Server** | In the editor, builds your server and runs it while you play | Joins the server at **Server Address** and **Server Port** |
| **Consensus** | Either opens this computer's test room, or joins it | The same |
| **Single Player** | Either starts a match of its own | The same |

A match with no player of this machine's waits for the first player who joins before its first tick, as on a dedicated
server.

To test two players, tick **Enable Multiple Instances** in **Debug > Customize Run Instances...** and set it to 2. Press
Play: both windows are in one match, with no menu and no code.

In Consensus, games that run at the same time share a test room. Once none of them runs, the next Play starts a new match
in a new room, also right after the editor's Stop.

A test run with `--script` ignores the flags: it calls `Session.start()` itself. Clear them before you release a game
whose menu decides.

## Starting, opening and joining a match

`Session` starts a match of this machine's own, starts one that others can join, joins theirs and leaves. In a match of
your own already, opening lets others into that one. These are plain calls, made from a menu's buttons:

```csharp
using Godot;
using PurrNet.Cheetah;

public partial class Lobby : Control
{
    LineEdit Code => GetNode<LineEdit>("Code");

    public void Host() => Session.Open(7777);                   // others can join, by its code or on UDP port 7777
    public void JoinRoom() => Session.Join(Code.Text);          // join the match with that code
    public void Direct() => Session.ConnectTo(Code.Text, 7777); // join a machine at that address, like "192.168.1.20"
    public void Leave() => Session.Leave();                     // leave it
    public void Alone() => Session.Start();                     // a match of this machine's own

    public override void _Ready() => Session.RoomChanged += Show;
    public override void _ExitTree() => Session.RoomChanged -= Show;

    void Show(string room) => GetNode<Label>("Room").Text = room;   // what others join with
}
```

The room is empty until the match is open: show it as it changes, not on the line after the call. Or await the call, below.

### Know how a join went

Joining takes a moment, and can fail. To know how it went, await it. The result says whether this machine is in the match,
and why not in words you can show the player. Opening a match works the same way: it is done once others can join.

```csharp
using Godot;
using PurrNet.Cheetah;

public partial class JoinMenu : Control
{
    LineEdit Code => GetNode<LineEdit>("Code");
    Label Line => GetNode<Label>("Line");

    public async void Join()
    {
        Line.Text = "Joining...";
        var result = await Session.JoinAsync(Code.Text);
        Line.Text = result.Ok ? "" : result.Message;     // "No room with the code K7QF2M is running..."
    }

    public async void Host()
    {
        Line.Text = "Opening a room...";
        var result = await Session.OpenAsync();
        Line.Text = result.Ok ? "Room: " + result.Room : result.Message;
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

**`Session.ConnectToAsync(address)`** is the same for an address, and `Session.OpenAsync(7777)` for a port. A match on a
port can be open without a room code: `result.Room` is empty then, and `result.Message` says why.

**From a menu scene** ([A menu before the match](scenes.md#a-menu-before-the-match)), a call that works changes to the
level and frees the menu. Check `IsInstanceValid(this)` after `await` before you write in the menu, and show the room code
in the level, from `Session.Room`.

### Show who is in the match

A plain script, such as a menu's, isn't simulated, so it can't hear the match's events. `Session` tells it when someone comes
or goes, and lists who is there:

```csharp
using Godot;
using PurrNet.Cheetah;

public partial class PlayerList : Label
{
    public override void _Ready()
    {
        Session.Connected += Count;
        Session.PlayerJoined += Joined;
        Session.PlayerLeft += Left;
    }

    public override void _ExitTree()
    {
        Session.Connected -= Count;
        Session.PlayerJoined -= Joined;
        Session.PlayerLeft -= Left;
    }

    void Count() => Text = $"{Session.Players.Count} playing";
    void Joined(PlayerID player) => Text = $"Player {player} joined, {Session.Players.Count} playing";
    void Left(PlayerID player) => Text = $"Player {player} left, {Session.Players.Count} playing";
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

A guest can read the joined code in `Session.room` (C# `Session.Room`) once connected. Use it for the room label.
In a Consensus room, `Session.region` (C# `Session.Region`) is [where the room is](consensus.md#show-the-rooms-region).
A solo match can have an empty code. `Session.join` returns `true` once the join is asked for, not once it worked: await
`Session.join_async` (C# `Session.JoinAsync`) for that.

To hide the menu when a guest is playing, read `Purr.status` each frame. In C# use
`GetNode<Node>("/root/Purr").Get("status").AsGodotDictionary()`. The `state` entry is 0 for offline, 1 while
connecting and 2 while playing. A guest has `state` equal to 2 and `server` false. A solo player also has
`state` equal to 2, with `server` true. On a host, `open` tells you whether it accepts new players.
The host can be open before the room label is ready. To share the code, await `Session.open_async` (C#
`Session.OpenAsync`), or listen to `Session.room_changed` (C# `Session.RoomChanged`). Hide the invite
when the host closes the room. The address can remain visible until the last guest leaves.

The same dictionary has the ping to the host (`ping_ms`) and the traffic: see
[Read the network counters](testing.md#read-the-network-counters).

If a final action matters, wait for its verified result before leaving. A press shown locally
can still be in flight when you disconnect. Allow for a timeout or a lost connection.

**Leaving, or a refused join, leaves you in no match** (`state` 0): the room clears, and the match's nodes go. Keep the menu
outside the match, so it can show the message and let the player try again. Handle `Session.disconnected` (C#
`Session.Disconnected`) for the reason and message.

To play alone after it, call `Session.start()` (C# `Session.Start()`). The new match begins at tick 0. Its host can
briefly show `state` 1 while its own player connects: wait for `state` 2 and a nonzero `player` before using that player.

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

The Output has a warning, like `Session.Kick: another machine runs this match, so this does nothing.` The call returns `false`.

A machine that leaves a match, is removed from one or can't join one hears why: see
[Show why a join failed](who-joins.md#show-why-a-join-failed).

## How many can play

Without a Settings attribute, **Project Settings > Cheetah > Max Players** defaults to 16.
An assembly Settings attribute replaces the project settings. For example, `[assembly: Settings(tickRate = 30)]`
takes its other settings from the attribute's defaults, not from the project's.

Every machine in a match needs a build with the same number. The game's other settings are in
[A game's settings](settings.md).

## Rooms on PurrNet's relay

Call `Session.Open()` with the default transport to open a room on PurrNet's relay.

A player anywhere can join with the room code. Nobody needs to forward a port. The match goes through the relay, so
players don't see each other's IP address. They reach it over WebRTC, or over a secure WebSocket where a network blocks
WebRTC.

Until you [link your PurrNet project](link-project.md), Player Hosted rooms are on PurrNet's shared test relay, which is
not for a released game.

Link it at the top of the **Cheetah** panel, at the bottom of the editor.

With a port, the room also listens on that UDP port: a machine on the same network, or a player on this one, joins it
directly at the host's address (`"127.0.0.1"` on this one), with no relay between them.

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

## Your own network, no relay

Ports and IP addresses are for a local network and for your own servers. To play over the internet, use
[a room code](#rooms-on-purrnets-relay).

Godot's own UDP carries the match instead of the relay. Set it on the `Purr` autoload before the match opens:

```csharp
using Godot;
using PurrNet.Cheetah;

public partial class LocalLobby : Control
{
    Node Purr => GetNode("/root/Purr");

    public override void _Ready()
    {
        Purr.Set("godot_network", true);                        // the next match opened or joined goes on Godot's UDP
        Purr.Connect("host_found", Callable.From<string>(room => Session.Join(room)));
    }

    public void Host() => Session.Open(7777);                   // Session.Room becomes "<this machine's address>:7777"
    public void Find() => Purr.Call("find_hosts");              // hosts on this network, found without typing
}
```

A machine that knows the address joins with `Session.Join("192.168.1.20:7777")`. `Purr.Call("find_hosts", false)` stops
looking.

`Purr.Set("bind_address", "127.0.0.1")` makes Godot's network listen on this machine alone (`"*"`, every address of
the machine, is the default): two Godots on one machine set it on both, before they open and join.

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

**Project Settings > Cheetah > Host Migration**, or `hostMigration = true` in your `[assembly: Settings(...)]` where
the game has one. It works in relay rooms, not on Godot's UDP and not for a machine joined with `Session.ConnectTo`.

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
`PlayerJoined` with `e.Rejoined` true when they're back, so [their character can wait for them](events.md#a-player-who-comes-back).
A player whose connection is lost for that long leaves too: joining with the same code gives them their seat back. Pausing
the game in the editor or stopping at a breakpoint is a freeze as well. After two more minutes the room lets them go, and
they have to join again. A player who is alone in the match is never dropped.

After a freeze longer than the timeout in a match with others, that machine logs a warning with how long it lasted. If a
player times out, look for that warning on both machines before you suspect the network or the relay. Shorter
freezes drop nobody, but the player still sees a hitch.

To avoid it, do the heavy work behind a loading screen, **before** you open or join a match.

## Dedicated servers

A dedicated server runs the match with no engine and no player in it, where players reach it.

Build it with **Project > Tools > Cheetah: Build Dedicated Server...**. Choose whether exported games or the editor's
Play join it (the other is refused), and Windows or Linux.

To test with a server as you make the game, set **Hosting Mode** to **Dedicated Server** and press Play: with **Editor**
in **Start Server Flags** the editor builds the server and runs it on this computer while you play, and with **Editor**
in **Start Client Flags** the game joins it. It starts over as the game's code changes. If it stops, the Output says why.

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
using Godot;
using PurrNet.Cheetah;

public partial class ServerLobby : Node
{
    public void First() => Session.ConnectTo("203.0.113.5/0", 7777);   // /0 makes a match. Session.Room then names it
    public void Others(string room) => Session.ConnectTo(room, 7777);  // the others, with that name
}
```

A join without `/<match>` gets no match, unless the server runs with `--one-match`.

Leave Godot's UDP off to join a server: it's for matches between players.
