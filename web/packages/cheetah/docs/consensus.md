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

## When a room won't open

- **No project**: rooms without one work on the dev server's pages and on a [temporary link](share-link.md) only.
  [Give `Simulation.load` a `projectKey`](link-project.md) and build again. Rooms made with a project and rooms made without one are apart.
- **Unregistered build**: a room takes only builds its project knows. `npm run dev` registers what you play. The first
  time, the room is refused with a link that signs you in to purrnet.dev. Open a room again once you have.
- **`npm run build`** registers what it built. On a build machine, set `PURR_CONSENSUS_PUBLISHER_TOKEN` to the token on
  your project's Relay page.
- **Another build**: everyone in a room runs the same one. Reload the page after you deploy.

## Watch a match again

purrnet.dev can play a room's match again, on your project's **Matches** page. It needs the simulation of the build that was
played, which is sent for you when you make a build with your project linked: the match's code and the data it reads,
never your art, view code or source files. One build for any platform is enough. A match you play while developing can't
be watched until you make a build of the same simulation. If its code was changed while it ran, it plays up to the change.

If the file can't be sent, a warning says why, and your build is still made. Build again to send it.

## What a room takes

- 2 to 64 players, at 1 to 120 ticks a second.
- Up to 254 bytes of input from each player every tick.
- Players up to about 400 ms from the room's region. Farther away, their inputs come too late to count: they move on
  their own screen and are put back. The machine it happens on warns about it. Pick a region near all the players.
- Nothing that needs a host: [hiding state](visibility.md), [endless worlds](chunks.md),
  [hitting what a player saw](physics.md#hitting-what-a-player-saw) and
  [your own check of who joins](who-joins.md) need a Player Hosted game or a dedicated server.
- No [native functions](native-functions.md) while the match starts.
- Every player's machine has the whole match, so a changed game could read what another player should not see.

A game that asks for more hears which limit it met when it opens a room.

## Get others' inputs sooner

Another player's input reaches you once the relay has closed its tick. Until then your page guesses it. If your pages also
have a faster way to each other, such as a WebRTC data channel, send your inputs over it too, and hand over what arrives.
The page then predicts with the real input.

First, let the room say whose connection is whose. Each WebRTC connection proves that it has a certificate, and the
certificate's fingerprint is in its offer or answer. So each player gives theirs in the match, where only they can:

```ts
import { command, Events, on, Simulated, withOwnership } from "@purrnet/cheetah";

// One for each player, for as long as they're in the room
export class Peer extends Simulated {
    fingerprint = "";

    @on(Events.PlayerJoined) static joined(e: Events.PlayerJoined) { Peer.spawn({ owner: e.player }); }

    @on(Events.PlayerLeft) static left(e: Events.PlayerLeft) {
        for (const peer of Peer.findAll()) if (peer.owner === e.player) peer.destroy();
    }

    @command @withOwnership connectsWith(fingerprint: string) { this.fingerprint = fingerprint; }
}
```

The page then uses a channel only while the room says that it's that player's:

```ts
import { type PlayerID, Session, Simulation } from "@purrnet/cheetah";
import { game } from "./game/game.js";
import { Peer } from "./peer.js";

const sim = await Simulation.load(game);
interface Link { player: PlayerID; fingerprint: string; channel: RTCDataChannel }
const links = new Set<Link>();

// Make each of this page's connections with it: new RTCPeerConnection({ certificates: [certificate] })
export const certificate = await RTCPeerConnection.generateCertificate({ name: "ECDSA", namedCurve: "P-256" } as EcKeyGenParams);

// "" for one that names none, or more than one: it could prove either
function fingerprintOf(description: RTCSessionDescription | null) {
    const named = new Set((description?.sdp.match(/^a=fingerprint:.*$/gim) ?? []).map(line => line.trim().toLowerCase()));
    return named.size === 1 ? [...named][0]! : "";
}

const isTheirs = ({ player, fingerprint }: Link) =>
    sim.entities(Peer).some(peer => peer.owner === player && peer.fingerprint === fingerprint);

function drop(link: Link) {
    links.delete(link);
    link.channel.onmessage = link.channel.onclose = null;
    link.channel.close();
}

Session.onPlayerLeft(player => { for (const link of [...links]) if (link.player === player) drop(link); });
Session.onDisconnected(() => { for (const link of [...links]) drop(link); });
Session.onConnected(() => { for (const link of [...links]) drop(link); });      // another room, joined from the last one

sim.onInput(({ tick, input }) => {                      // each of your inputs, as it's sent to the room
    const message = new Uint8Array(4 + input.length);
    new DataView(message.buffer).setUint32(0, tick);
    message.set(input, 4);
    for (const link of links) if (link.channel.readyState === "open" && isTheirs(link)) link.channel.send(message);
});

// Call it once both descriptions of `connection` are set, with the player it's said to be to
export function connected(player: PlayerID, connection: RTCPeerConnection, channel: RTCDataChannel) {
    const link = { player, fingerprint: fingerprintOf(connection.remoteDescription), channel };
    const closed = channel.readyState === "closing" || channel.readyState === "closed";
    if (!Session.room || player === sim.status.player || !link.fingerprint || closed) return channel.close();
    sim.entities(Peer).find(peer => peer.isOwner)?.connectsWith(fingerprintOf(connection.localDescription));
    links.add(link);
    channel.binaryType = "arraybuffer";
    channel.onclose = () => drop(link);
    channel.onmessage = ({ data }: MessageEvent<unknown>) => {
        if (!(data instanceof ArrayBuffer) || data.byteLength < 5 || data.byteLength > 258) return;   // a tick, and 1 to 254 bytes
        if (!isTheirs(link)) return;
        const tick = new DataView(data).getUint32(0);
        sim.addUnverifiedInput({ player, tick, input: new Uint8Array(data, 4) });
    };
}
```

The room's closed ticks still decide the match. An input that is wrong, late or never arrives costs what a wrong guess
does: the page corrects itself once the tick closes. So the channel needs neither order nor resends.

- `addUnverifiedInput` returns false for an input it doesn't use, for example because its tick has closed already. That's
  normal and needs no handling.
- A player whose inputs keep differing from the closed ticks isn't listened to for the next 300 ticks.
- Make sure whose connection it is each time you use it, as above, so that nobody can send inputs in another player's name.
  Don't believe a `PlayerID` the other side names.
- `Session.onPlayerLeft` alone isn't enough. A `PlayerID` is a seat, and when someone else takes it between two frames, the
  page hears of neither. Joining another room from this one calls `Session.onConnected`, and not `Session.onDisconnected`.
- The others get your input before its tick closes, so a changed game could react to it in the same tick. Don't send
  inputs this way in a game where that matters.
- A direct connection shows the players each other's IP address.

While you're in a room, a change you save waits until you leave it. The match you're in plays on.
