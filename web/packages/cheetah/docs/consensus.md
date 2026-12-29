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

## When a player's Wi-Fi stalls

A room doesn't wait for a late input, so each player's inputs are sent early enough to arrive in time. On a connection
that stalls now and then, as Wi-Fi often does, they are sent earlier still. Everything that player does then reaches the
others later, not only what was caught in a stall. With 90 ms stalls twice a second, that's about 80 ms later, and about
1 input in 100 is too late instead of 1 in 6. It goes back down once the stalls end. There is no setting for it.

The ping doesn't show this, since it leaves out the time an input waits at the relay. If a player looks late to everyone
while their ping is low, try a cable, or turn off what makes the Wi-Fi stall, such as AirDrop on a Mac.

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
import { command, Events, on, Simulated, withOwnership, type i32 } from "@purrnet/cheetah";

// One for each player, for as long as they're in the room
export class Peer extends Simulated {
    fingerprint = "";
    stay: i32 = 0;                  // which of the match's joins this is: a seat can go to someone else
    static joins: i32 = 0;
    static match = 0;               // tells it from another match of the same code. A roll has 24 bits, so two

    @on(Events.Started) static started() { Peer.match = Math.random() + Math.random() / 0x1000000; }

    @on(Events.PlayerJoined) static joined(e: Events.PlayerJoined) {
        Peer.joins += 1;
        Peer.spawn({ owner: e.player, stay: Peer.joins });
    }

    @on(Events.PlayerLeft) static left(e: Events.PlayerLeft) {
        for (const peer of Peer.findAll()) if (peer.owner === e.player) peer.destroy();
    }

    @command @withOwnership connectsWith(fingerprint: string) { this.fingerprint = fingerprint; }
}
```

A player could give another's fingerprint there, and pass your offer on to them. So each page also names its channel after
the match, its own player's stay in it and the other's. The name goes through the connection, where nobody between the two can
change it.

The page makes each connection for one player's `Peer`, and uses it only once the other page's channel has the right name,
and while that `Peer` is there and has the fingerprint the connection proved:

```ts
import { type PlayerID, Session, Simulation } from "@purrnet/cheetah";
import { game } from "./game/game.js";
import { Peer } from "./peer.js";

const sim = await Simulation.load(game);
interface Link { room: string; peer: Peer; connection: RTCPeerConnection; channel: RTCDataChannel; named: boolean }
const links = new Set<Link>();

// "" for a description that names no fingerprint, or more than one: it could prove either
function fingerprintOf(description: RTCSessionDescriptionInit) {
    const named = new Set((description.sdp?.match(/^a=fingerprint:.*$/gim) ?? []).map(line => line.trim().toLowerCase()));
    return named.size === 1 ? [...named][0]! : "";
}

// This page's certificate, and its fingerprint as an offer says it
const certificate = await RTCPeerConnection.generateCertificate({ name: "ECDSA", namedCurve: "P-256" } as EcKeyGenParams);
const probe = new RTCPeerConnection({ certificates: [certificate] });
probe.createDataChannel("");
const fingerprint = fingerprintOf(await probe.createOffer());
probe.close();

function drop(link: Link) {
    links.delete(link);
    link.named = false;
    link.connection.ondatachannel = link.channel.onclose = null;
    link.connection.close();
}

// Whether both the other page and the room say that it's theirs. Once the room says it isn't, it's over for good
function isTheirs(link: Link) {
    const { peer, connection } = link;
    // One that's pending, such as a provisional answer, may be what the connection goes by already
    const proves = [connection.currentRemoteDescription, connection.pendingRemoteDescription].flatMap(d => d ? [fingerprintOf(d)] : []);
    if (!peer.alive || peer.fingerprint !== "" && proves.some(one => one !== peer.fingerprint)) drop(link);
    return link.named && peer.fingerprint !== "" && proves.length > 0;
}

// Joining another room from this one says no onDisconnected
function leftRoom() { for (const link of links) drop(link); }
Session.onDisconnected(leftRoom);
Session.onRoomChanged(room => { for (const link of links) if (link.room !== room) drop(link); });
Session.onConnected(() => {
    leftRoom();
    sim.entities(Peer).find(peer => peer.isOwner)?.connectsWith(fingerprint);
});

sim.onInput(({ tick, input }) => {                      // each of your inputs, as it's sent to the room
    const message = new Uint8Array(4 + input.length);
    new DataView(message.buffer).setUint32(0, tick);
    message.set(input, 4);
    for (const link of links) if (isTheirs(link) && link.channel.readyState === "open") link.channel.send(message);
});

// A connection to `player`, whom Session.players has. Both pages call it, and your game passes on the offer, the answer and
// the candidates, only between players whom its server knows to be in the same room. It closes when either leaves the room:
// whoever takes the seat next needs another
export function connectTo(player: PlayerID): RTCPeerConnection | null {
    const peer = sim.entities(Peer).find(peer => peer.owner === player);
    const mine = sim.entities(Peer).find(peer => peer.isOwner);
    if (!Session.room || !peer || !mine || peer.isOwner) return null;
    const match = `${Session.room} ${Peer.match}`;
    const name = `${match} ${mine.stay} ${peer.stay}`, others = `${match} ${peer.stay} ${mine.stay}`;
    const connection = new RTCPeerConnection({ certificates: [certificate] });
    const channel = connection.createDataChannel(name, { ordered: false, maxRetransmits: 0 });
    const link: Link = { room: Session.room, peer, connection, channel, named: false };
    links.add(link);
    channel.onclose = () => drop(link);
    connection.ondatachannel = ({ channel: theirs }) => {   // each page sends on its own channel, and hears the other's
        if (link.named || theirs.label !== others) return drop(link);
        link.named = true;
        theirs.binaryType = "arraybuffer";
        theirs.onmessage = ({ data }: MessageEvent<unknown>) => {
            // A tick, and 1 to 254 bytes
            if (!(data instanceof ArrayBuffer) || data.byteLength < 5 || data.byteLength > 258) return;
            if (!isTheirs(link)) return;
            const tick = new DataView(data).getUint32(0);
            sim.addUnverifiedInput({ player, tick, input: new Uint8Array(data, 4) });
        };
    };
    return connection;
}
```

The room's closed ticks still decide the match. An input that is wrong, late or never arrives costs what a wrong guess
does: the page corrects itself once the tick closes. So the channel needs neither order nor resends.

- `addUnverifiedInput` returns false for an input it doesn't use, for example because its tick has closed already. That's
  normal and needs no handling.
- A player whose inputs keep differing from the closed ticks isn't listened to for the next 300 ticks.
- Make sure whose connection it is each time you use it, as above, so that nobody can send inputs in another player's name.
  Don't believe a `PlayerID` the other side names.
- Hold on to the player's `Peer`, not only to their `PlayerID`. That's a seat, and when someone else takes it between two
  frames, the page hears no `Session.onPlayerLeft`.
- A page that fell behind takes no such inputs and gives out none until it has played every closed tick in which a player
  came or went, as it still shows who had the seat before.
- The others get your input before its tick closes, so a changed game could react to it in the same tick. Don't send
  inputs this way in a game where that matters.
- A direct connection shows the players each other's IP address. Someone in two rooms can also pass offers on between them,
  and the page only closes such a connection once it's made. If players shouldn't see each other's address, use a TURN
  server and give the connection `iceTransportPolicy: "relay"`.

While you're in a room, a change you save waits until you leave it. The match you're in plays on.
