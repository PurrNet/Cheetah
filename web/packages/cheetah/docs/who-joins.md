<!-- Written by the framework's docs tool from its shared page who-joins.md: edit that page and write it again, not this file. -->

# Who may join a match

Out of the box anyone who has your game can join a match. To let in only people you know (a Steam account, a login, a
password), write one class with two halves. The **joining machine** makes a proof, and the **machine that hosts** checks
it and returns the player's account, or why they can't join.

That takes a machine that hosts, and rooms have none by default. Load the page with
`Simulation.load(game, { hosting: "player-hosted" })`, or run a [dedicated server](network.md#dedicated-servers).

```ts
import { AuthenticationResult, MatchAuthenticator } from "@purrnet/cheetah";

export class LoginAuth extends MatchAuthenticator<string> {
    // On the page that joins: a browser has no Steam, so your site's own login
    getClientPayload(): string {
        const token = localStorage.getItem("login");
        if (!token) throw new Error("Sign in, then join.");      // what the player reads
        return token;
    }

    // On the machine that hosts
    async validateClientPayload(token: string): Promise<AuthenticationResult> {
        const answer = await fetch("https://login.example.com/me", { headers: { authorization: `Bearer ${token}` } });
        if (!answer.ok) return AuthenticationResult.deny("Sign in again.");
        return AuthenticationResult.accept((await answer.json()).id);
    }
}
```

Name the module in `vite.config.ts`:

```ts
export default defineConfig({ plugins: [purr({ authenticator: "./src/auth.ts" })] });
```

You join matches the same way as before. The proof is sent for you, and a player is in the match only once the check
accepts them.

- **The account is who the player is.** It must be unique to the player and never change, like a Steam ID. Someone who
  returns with the same account gets the same player ID while the match still holds their slot.
- **Don't trust the proof** until you've checked it. Anyone can send anything.
- **Each half may take its time**, up to 30 seconds. The proof is up to 4,096 bytes, and travels encrypted.
- If the check throws, the player is refused and the error is in the host's log.
- When you open a room with an authenticator, your own player makes a proof and your game checks it locally
  before anyone can join. If refused, you hear a denied disconnect with the reason. A match you were playing alone
  keeps running and you can try again. Without an authenticator, opening skips this step.
- A match your machine [runs with no player of its own](network.md#what-starts-a-match) opens without that check. Your
  player is checked if you join it from the same machine, and the match goes on whatever the answer is.

## Recovering a player after host migration

Opening binds the original host's verified account to their existing player. After migration, the new host
checks every returning player's proof again, including the original host's. The same verified account gets
the same player ID, even on a fresh machine, while the last handover still holds that slot.

For example, Ana opens a room as player 1 and Ben joins as player 2. Ana loses her connection.
Ben takes over as player 2. Ana rejoins the same room and presents fresh proof for the same account.
She gets player 1 back if the slot is still hers. Ben remains the host.

Check the game's state separately from the player number. If your leave handler destroyed Ana's
character and cleared her basket, getting player 1 back won't restore either. In a migration test,
give Ana a distinctive item before the disconnect. Check both her ID and the item when she returns.

## When a player number is reused

Cheetah gives a new arrival an unused slot first. Once all slots have been used, it can give away
the eligible slot whose player has been away longest. There is no minimum hold time. In a three-player
room, if player 3 leaves and a fourth account joins, that account can become player 3 immediately.
The old cookie no longer identifies that slot.

A [Consensus room](consensus.md) does the same, but keeps the slot of a player whose connection was lost for two minutes.
Whoever comes back after somebody else got their slot joins as someone new, with another number.

- On leave, release the player's reservations and remove private inventory and permissions attached to
  the player number. The fourth account's join has `e.rejoined` false, so create a fresh player record
  there ([A player who comes back](events.md#a-player-who-comes-back)). Keep shared progress, like the ferry's
  cargo and route, on the match.
- For progress that belongs to a person across connections, use trusted storage keyed by a verified
  account. The join tells the simulation a player number, and whether its player was in this match before,
  but not their account. Neither a shared password nor a token stored in public match state proves ownership.

## When the same account joins twice

In a match hosted by Cheetah, the host checks the proof **before checking for a free player slot**. A new account
can pass your check and still hear `Full`. Build the roster from player join and leave events, keyed by player ID.
The order in which proofs pass doesn't tell you which player ID each account will get.

The current host keeps their player. A remote attempt to take that slot is denied.
For a guest, if you accept the same account on a second connection while the first is playing, the second takes over the same
player, even in a full match. The match sees no leave or join event for that switch. The host sends the old
connection a kick with the message “Your account joined this match from another connection.” If that packet
doesn't arrive, the old connection can still time out.

To keep the first connection instead, have your login service enforce one active login and deny a second one
in your check. Allow the original login to reconnect. Avoid marking an account as playing just because its
proof passed.

## What the host can see

The check runs on the machine that hosts. **When a player hosts, they have your check's code and everything in it**, so a
key that must stay secret (Steam's publisher key above) belongs on a server you run. Set it in the server's environment,
and never write it in the script. For matches that players host, use a check that needs no key.

The check runs inside the host's game, so it can read what the game holds: a room password the host typed, for one.
Each machine keeps an id of its own as the account, and the joining machine sends it with the password it was given:

```ts
import { AuthenticationResult, MatchAuthenticator } from "@purrnet/cheetah";

// Your menu sets it: the room's on the host, the one typed on a joining page
export const room = { password: "" };

interface Entry {
    player: string;      // this browser's own id
    password: string;    // what the player typed to join
}

export class RoomPassword extends MatchAuthenticator<Entry> {
    // On the page that joins
    getClientPayload(): Entry {
        let player = localStorage.getItem("player");
        if (!player) localStorage.setItem("player", (player = crypto.randomUUID()));
        return { player, password: room.password };
    }

    // On the machine that hosts: the player's page, with the password they gave the room
    validateClientPayload(entry: Entry): AuthenticationResult {
        return typeof entry?.player === "string" && entry.player !== "" && entry.password === room.password
            ? AuthenticationResult.accept(entry.player)
            : AuthenticationResult.deny("Wrong password.");
    }
}
```

- The password travels encrypted to the host alone.
- The password proves only that someone knows the password. Anyone who also knows another player's id can
  take over that player's live connection. For verified identity, use the account returned by a trusted login service.

Tabs on the same origin normally share `localStorage`, so they send the same id here. Test separate players in
separate browser profiles. An invite URL with `?join=` starts the join during `Simulation.load`. Set the password
and register `Session.onDisconnected` before loading. The invite already calls for a join, so skip `Session.join`.

## On a dedicated server

A dedicated server runs the same class. It has no engine in it, so the build puts a small program beside it that does, and
the server starts that program by itself:

```
my-server(.exe)
my-server.auth/            the program: ship it with the server
my-server.authenticator    names it
```

A server built for Linux has Linux' own program beside it, whatever system you build on: the first build downloads it
once. On the Linux machine, `chmod +x my-server` is still all you do.

The build starts your check once and waits until it can answer. One that can't start is a warning that says why: if it only
needs what the server's own machine has (a secret, for example), it starts there. A server whose check can't start on its own
machine says why and lets nobody in.

Environment variables you give the server reach your check. A server built without an authenticator says so and stops,
unless you start the executable with `--anonymous` to let anyone in.
The [web launcher](network.md) adds this flag automatically when there is no authenticator.
Omit it from `npx purr-server run`.

The program is Node (about 90 MB) and your module as one file. `npx purr-server build` reads the authenticator from
`vite.config.ts`. There's no page there, so keep `window` and `document` inside `getClientPayload`. Code under
`if (import.meta.env.SSR)` is only in the server's copy, so a page never carries it.

## Show why a join failed

When a machine leaves a match, is removed from one or can't join one, you can show why. This hears all of them, whenever they
happen. For the join you are making, you can also await it: [Know how a join went](network.md#know-how-a-join-went).

```ts
import { Session } from "@purrnet/cheetah";

Session.onDisconnected(({ reason, message }) => {
    if (reason === "denied") document.querySelector("#why")!.textContent = message;    // "Sign in again."
});
```

| C#, C++ | GDScript | TypeScript | What happened |
|---|---|---|---|
| `Left` | `LEFT` | `"left"` | This machine left |
| `TimedOut` | `TIMED_OUT` | `"timed-out"` | The host never answered, or stopped. `message` says the address and what to check |
| `WrongBuild` | `WRONG_BUILD` | `"wrong-build"` | The host runs another build of the game. `message` says what differs |
| `ServerLeft` | `SERVER_LEFT` | `"server-left"` | The host left |
| `Failed` | `FAILED` | `"failed"` | The match couldn't start or be found |
| `Ended` | `ENDED` | `"ended"` | The match ended for everyone |
| `Kicked`, `Banned` | `KICKED`, `BANNED` | `"kicked"`, `"banned"` | The host removed this player. `message` is what it said |
| `Full` | `FULL` | `"full"` | The match is full |
| `Closed` | `CLOSED` | `"closed"` | The host closed the match to new players |
| `Denied` | `DENIED` | `"denied"` | The check refused the player. `message` is what it said |

Joining, hosting or starting a match ends the one this machine was in with nothing heard: it isn't a disconnect, so a
menu that writes `message` in a label keeps it. Leaving, a kick, a refused join and a failure are heard, with their
reasons, and a join that fails is heard once, as its failure.

## Good to know

- **A guest disappears without leaving.** In a standalone match the host drops a connected guest after
  the game's [timeout](settings.md), five seconds unless you change it, without hearing from it. Leave explicitly for a prompt disconnect. A test that kills a guest
  process should wait for the game's leave handler and allow extra time for the host to process the timeout.

- **One account in one run of the game.** A game that was in a match as one account, and tries that same match as
  another, is denied until the game starts again.
- Only the proof is encrypted on a plain UDP connection, not the match. The check proves the player to the host, and
  doesn't prove the host to the player.
