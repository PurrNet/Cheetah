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

Set it as the page loads the game: `Simulation.load(game, { hosting: "player-hosted" })`, or `"consensus"`,
`"dedicated-server"` and `"single-player"`.

### Sending fewer inputs

By default the page sends input every tick. Each player can opt in to sending fewer inputs with
`Simulation.load(game, { changesOnly: true })`.

The page sends the first input and each change immediately, then every tick until confirmed or replaced.
After 60 ticks without sending input, it sends the current input again and repeats it until confirmed or
replaced. Every input transmission resets the timer, including retries.

- In [Consensus](consensus.md#sending-fewer-inputs), the page also sends the current input once with each
  300-tick match hash. This resets the timer. The checkpoint alone needs no retry. At 30 ticks a
  second or less, the page refreshes after one second to avoid timing out. While uploading a copy
  of the world to a joining player, the page sends input every tick to pace the upload.
- In Player Hosted (including direct connections) and Dedicated Server, joining players still acknowledge
  frames while idle. One packet can acknowledge two ticks. If the server echoes an acknowledgment too
  late for the input it could have carried, the client can start sending inputs earlier. It still needs
  real inputs to learn when it can send later again. An acknowledgment alone never confirms input or
  resets the timer.
  A packet can carry repeated inputs between changes because the server takes a consecutive run of ticks.
  The host still sends the match to every player.

Movement consumed each tick and inputs with rewind timestamps still go every tick. A moving camera can also
change the input every tick. During quiet periods the client gets fewer timing samples. If the connection
slows down, a short press can arrive late or be missed before the client adjusts.

## What starts a match

A match starts when something starts it. `Simulation.load(game, { start: true })` starts one on this page as it loads, with
this page as its host. Without `start`, the page is in no match until your code calls `Session`. Leaving a match leaves the
page in none, until your code starts another.

## Starting, opening and joining a match

`Session` starts a match of this machine's own, starts one that others can join, joins theirs and leaves. In a match of
your own already, opening lets others into that one. These are plain calls, made from a menu's buttons:

```ts
import { Session } from "@purrnet/cheetah";

const code = document.querySelector<HTMLInputElement>("#code")!;
const room = document.querySelector("#room")!;

document.querySelector("#host")!.addEventListener("click", () => Session.open());          // others can join
document.querySelector("#join")!.addEventListener("click", () => Session.join(code.value)); // join the match with that code
document.querySelector("#leave")!.addEventListener("click", () => Session.leave());        // leave it
document.querySelector("#alone")!.addEventListener("click", () => Session.start());        // a match of this page's own

Session.onRoomChanged(code => { room.textContent = code; });   // what others join with
```

The room is empty until the match is open: show it as it changes, not on the line after the call. Or await the call, below.

### Know how a join went

Joining takes a moment, and can fail. To know how it went, await it. The result says whether this machine is in the match,
and why not in words you can show the player. Opening a match works the same way: it is done once others can join.

```ts
import { Session } from "@purrnet/cheetah";

const code = document.querySelector<HTMLInputElement>("#code")!;
const line = document.querySelector("#line")!;

document.querySelector("#join")!.addEventListener("click", async () => {
    line.textContent = "Joining...";
    const result = await Session.join(code.value);
    line.textContent = result.ok ? "" : result.message;     // "No room with the code K7QF2M is running..."
});

document.querySelector("#host")!.addEventListener("click", async () => {
    line.textContent = "Opening a room...";
    const result = await Session.open();
    line.textContent = result.ok ? "Room: " + result.room : result.message;
});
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

### Show who is in the match

A plain script, such as a menu's, isn't simulated, so it can't hear the match's events. `Session` tells it when someone comes
or goes, and lists who is there:

```ts
import { Session } from "@purrnet/cheetah";

const line = document.querySelector("#players")!;

Session.onConnected(() => { line.textContent = `${Session.players.length} playing`; });
Session.onPlayerJoined(player => { line.textContent = `Player ${player} joined, ${Session.players.length} playing`; });
Session.onPlayerLeft(player => { line.textContent = `Player ${player} left, ${Session.players.length} playing`; });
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

Each `on...` gives back a function that takes the listener off again.

- **A player is told once the host has them**, so nobody is listed and taken back a moment later.
- **A Consensus room has no host**, so nothing says that its host changed.
- **In simulated code**, use the match's own events: [Events](events.md).

A page joins by room code. For a manual join, call `await Simulation.load(game)` before `Session.join(code)`.
Until it joins, opens or starts one, the page is `"offline"`. A page playing solo goes from `"connecting"` to `"connected"` with `sim.status.server === true`. A guest is
`"connected"` with `server === false`. During host migration the new host can briefly be `"connecting"` again.

Use `sim.status.state` to decide whether the page is connected. `sim.status.reason` defaults to `"left"`
even while connected. Read it when the page goes offline.

After `Session.leave()` or a refused join, the page goes offline, and `Session.room` and `Session.region`
([where a Consensus room is](consensus.md#show-the-rooms-region)) clear, as they do in `sim.status`. Stop drawing the match
when the page goes offline. The last displayed entities
can still be present until a later frame. Keep calling `sim.frame()` and use `Session.onDisconnected`
to show the reason. To test cleanup, wait with a deadline for the callback and for the old player
to disappear from `sim.entities(...)`. Call `Session.start()` to play solo.

To check that the match processed the departure, watch for the player's removal on another
connected page before closing the first browser. A dedicated server can keep the same room open
after the last player leaves. Clear private grants and baggage on departure before reusing a seat.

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

The call throws `PWB0014` with the reason, like `Session.kick: another machine runs this match, so this does nothing.`

A machine that leaves a match, is removed from one or can't join one hears why: see
[Show why a join failed](who-joins.md#show-why-a-join-failed).

## How many can play

`purr({ maxPlayers: 8 })` in `vite.config.ts`. 16 unless you set it.

Every machine in a match needs a build with the same number. The game's other settings are in
[A game's settings](settings.md).

## Rooms on PurrNet's relay

Call `Session.open()` with the default transport to open a room on PurrNet's relay.

A player anywhere can join with the room code. Nobody needs to forward a port. The match goes through the relay, so
players don't see each other's IP address. They reach it over WebRTC, or over a secure WebSocket where a network blocks
WebRTC.

Until you [link your PurrNet project](link-project.md), Player Hosted rooms are on PurrNet's shared test relay, which is
not for a released game.

Give the project's key as the page loads the game: `Simulation.load(game, { projectKey: "..." })`.

### Choose the code

A room gets a random code. Give one of your own to open the room players already know about, for example a tournament's:

```ts
Session.open({ code: "FRXDAY" });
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

Browsers meet through a relay. For a local two-browser test, set `PURR_HIDDEN=1` and run `npx purr-relay`.
Give both pages the loopback address it prints. [Two machines](testing.md#two-machines) shows how to
open the room, join it and check both players. For a [local dedicated server](testing.md#join-a-local-dedicated-server),
request one match with `CODE/0` and share the resulting `sim.status.room` with the other players.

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

`purr({ hostMigration: true })` in `vite.config.ts`. It works in relay rooms.
Watch `sim.status.server` to see when this page takes over. It can become true while the state is still
`"connecting"`. A successful handover does not call `Session.onDisconnected`. The new host starts a fresh
time travel history at tick zero. `sim.travel.first` and `sim.travel.last` refer to that history, while a
season clock stored in the simulated world continues from its previous value.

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

After a freeze longer than the timeout in a match with others, that machine logs a warning with how long it lasted. If a
player times out, look for that warning on both machines before you suspect the network or the relay. Shorter
freezes drop nobody, but the player still sees a hitch.

To avoid it, do the heavy work behind a loading screen, **before** you open or join a match.

Build the scene and compile its shaders first. In Three.js:

```ts
await renderer.compileAsync(scene, camera); // Behind the loading screen
renderer.render(scene, camera);             // The first draw uploads the textures
Session.open();                             // Or Session.join(code)
```

## Dedicated servers

A dedicated server runs the match with no engine and no player in it, where players reach it.

Build and start it from the project's folder:

```sh
npx purr-server build                 # dist/server/<name>-server
npx purr-server run --port 7777       # builds and starts it, and prints its room
```

By default, Vite clears `dist` on each page build, including `dist/server`. Keep server files out of the
published site. To rebuild either side independently, use `npx purr-server build --release --out server-build`
and publish only the page's `dist` folder. Rebuild both sides after changing simulation code or settings.

If you have several Cheetah installations, set `PURR_COMMAND` to the absolute path of the same
executable in every shell that builds the page or server. To pin it in the project instead, on Windows for example, use
`purr({ purr: "D:/tools/purr/bin/purr.exe" })` in the Vite plugins list, with `PURR_COMMAND` unset, and run
`npx purr-server build --purr "D:/tools/purr/bin/purr.exe" --release --out server-build`.
If either build fails, stop before launching the server. An executable left by an earlier build
can still start and reject the new page as a different simulation.

For `vite build` pages, use `--release` to keep server symbols or `--distribution` to strip them.
For `vite dev`, omit both flags. `--linux` builds a Linux server on any system. Read the room from stderr.

The server build reads the production Vite configuration, including `tickRate`, `maxPlayers`, `title`
and the authenticator. Explicit command-line options override those values. Keep simulation settings
the same as the page's. For a local relay, pass `--relay <url>` to `npx purr-server run`. When starting
the built executable directly, set its `PURR_RELAY` environment variable to that URL instead.

A Linux server can be built on any system. It runs on Ubuntu 20.04, Debian 11 and newer with nothing to install.
After copying it there from Windows, run `chmod +x` on it once.

**When using the launcher**, `npx purr-server run` uses the project's authenticator if configured.
Otherwise it passes `--anonymous` to the executable for you. Use `--no-anonymous` only if your
own C code handles admission. With `PURR_HIDDEN=1`, pass `--frames <n>` to the launcher or
the executable. This counts server loop updates, including idle ones. To stop after a specific
match tick, check the tick in the test and keep a separate timeout.

Start the built executable with `--port <n>`, `--anonymous` (anyone may make and join matches; a game with an
[authenticator](who-joins.md) asks that instead, and needs no `--anonymous`) and `--udp-only` (direct UDP, without a
room on the relay). `--help` lists the rest.

**For one match everybody joins**, start it with `--one-match`: the first player who connects starts the match, and the
others join it, all by the server's address or room alone, with no `/0`.

Without that, a server runs many matches. The first player asks it for one with `/0`, and the others join that match by
the room it names:

```ts
import { Session } from "@purrnet/cheetah";

export function first(serverRoom: string) {
    Session.join(`${serverRoom}/0`);                // the room the server printed. /0 makes a match: Session.room then names it
}

export function others(room: string) {
    Session.join(room);                             // the others, with that name
}
```

A join without `/<match>` gets no match, unless the server runs with `--one-match`.
