<!-- Written by the framework's docs tool from its shared page commands.md: edit that page and write it again, not this file. -->

# Commands and ownership

A button, a menu, a chat box or a test is this machine's code: it can't change the match by itself. It sends a
**command**. The server chooses the tick and supplies the player who sent it. Every player's machine then runs the
same command on that tick, if it can see [what the command uses](#who-runs-a-command).

Every command says who may send it:

- **Only the owner** of the object it is called on (see [owners](spawning.md)). Use this for what a player does to
  their own things.
- **Any player**, with the sender handed to the command. Check the sender yourself before acting: a cheater can send
  any command with any values.

A command with neither is refused.

A number a player sends is never NaN or infinity, and otherwise it's whatever they sent: check it, as `Rename` checks its
text below.

```ts
import { command, noPlayer, Simulated, withOwnership, type i32, type PlayerID, type Sender } from "@purrnet/cheetah";

export class Racer extends Simulated {
    displayName = "Player";
    taken = false;
    cheers: i32 = 0;
    lastCheer: PlayerID = noPlayer;

    // Only the player who owns this racer may rename it
    @command @withOwnership rename(newName: string) {
        if (newName.length === 0 || newName.length > 16) return;
        this.displayName = newName;
    }

    // Any player may take a racer nobody has taken
    @command claim(sender?: Sender) {
        if (this.taken) return;
        this.taken = true;
        this.giveOwnership(sender!);
    }

    // Any player may cheer, and the racer keeps who did last
    @command cheer(sender?: Sender) {
        this.cheers += 1;
        this.lastCheer = sender!;
    }
}
```

## Sending a command from this machine's code

An unowned scene object can receive a command from any player when the command takes the sender.
In the example above, the claim command checks that the racer is free before giving ownership to the sender.
After that, only its owner can rename it.

Call the command from plain code as a method of the object. Leave out the sender. The call queues a request.
Read the result when the match applies it. Even a successful send can reach a handler whose game rules refuse it.

```ts
import type { Simulation } from "@purrnet/cheetah";
import { Racer } from "./racer.js";

export function onRenameClicked(sim: Simulation, text: string) {
    const mine = sim.entities(Racer).find((racer) => racer.isOwner);
    mine?.rename(text);
}

export function onCheerClicked(sim: Simulation) {
    for (const racer of sim.entities(Racer)) racer.cheer();
}
```

The page calls a command on an object from `sim.entities(Racer)`, and a static one on its class, `Score.add(5)`.
Write the sender as an optional last parameter, `sender?: Sender`, so the page calls it with the values alone. Write
it `sender: Sender` where only the match calls it.

The match also supplies physics components and `PurrAnimator`. Mark those optional before the sender.
A `Simulated` parameter such as `ballot: Ballot` is a reference the caller sends. Validate it in the match.
If the command always acts on the same entity's ballot, put `cast(choice: i32)` on `Ballot` with
`@command @withOwnership` and call `entity.ballot.cast(choice)` on the page.

A command sent while this machine is in no match, or while too many are still waiting to be sent, isn't kept for later. It's
an error that says which command and why, like `Health.Refill wasn't sent: this machine is in no match.`

## What a command can carry

Numbers, `i32`, enums (including `const enum`), booleans, `string` (and a union of texts), `Vec2`, `Vec3`, `Quat`, a player, an entity, and lists of those (not `string[]`).
You can send a struct of those values or a list of structs. A struct inside a list can't contain text or another list.
Use the enum type throughout. For example, pass `CellKind.Mirror` to a parameter of type `CellKind` and store it
in a `CellKind` field or a `CellKind[]`. An `i32` takes an enum's value as its number, as in TypeScript.
A `Map` or a `Set` can't be sent.

Use [input](input.md) for a held control such as throttle. The match samples it every tick.
For a discrete action such as switching tracks, send one command when the player presses the button.
For voice chat or a cursor, which no rule of the game depends on, send a [packet](packets.md).

You can send many commands at once, like one for each object a player places from a blueprint. They all arrive, in
the order you sent them: the match runs up to 16 of a player's commands in a channel each tick, and the rest wait
their turn. A command is refused, with a message, once 4,096 are waiting in its channel, which only code that sends
without stopping gets to. A headless test can run hundreds of frames between ticks, so have it send a request once
and wait for its result in the match, with a timeout.

## Who runs a command

The server runs every command. A player's machine runs it too when it can see what the command works on: the object
it is called on, the objects you pass to it, and the parts of them that its code uses. If you don't
[hide anything](visibility.md), that is every player.

A player who can't see one of those doesn't receive the command, or the values it was called with. They receive what
it changed, on the objects they can see. So a card kept in a part only its owner sees needs nothing more: the command
that picks it uses that part, and stays between the owner and the server
([the card table](visibility.md#audiences-of-several-players)).

This one uses nothing hidden, but what it is called with is private. `@secret` keeps it on the server, whatever
its code uses:

```ts
import { command, secret, Simulated, type i32, type PlayerID, type Sender } from "@purrnet/cheetah";

export class Referee extends Simulated {
    reports: i32 = 0;    // everyone sees how many there were

    // No other player learns who was reported
    @command @secret report(player: PlayerID, sender?: Sender) {
        if (player !== sender) this.reports += 1;
    }
}
```

- The mark is for a game that hides state. In one that hides nothing, every machine runs the whole match and needs
  every command, so the mark is allowed there and changes nothing.
- A command that changes who sees what stays on the server without the mark.
- What a command changes on a machine that didn't run it is sent to that machine. For one called many times a second,
  prefer to let the players who see its results run it.

## Acting on a predicted turn

A client can show tick 90, when the stone stops, while the server is still on tick 87. A launch sent now can
run on tick 88 and fail the server's “still moving” check. The request carries no instruction to wait for tick 90.
It can also run later if delivery takes time or an earlier ordered command is missing.

For a one-shot action, enable the button on a [verified event](events.md) announcing the turn. Still check the
sender, turn and phase in the handler. Two players can act on the same confirmed state.

The same timing matters after a scene change. A guest can already see a new object while the server
is still in the previous scene. A command addressed to that object can arrive before it exists.
Wait for confirmation of the new scene and its target before enabling the action.

For example, give a shared machine each job's round, ticket and step. Send all three with a request. Reject a
stale ticket or step, report a busy arm separately, and advance the step on success. A second request for the
same step then can't operate the arm twice. Retry a busy request only while that same step is current, with a
deadline. A fixed delay alone can't tell you whether the first request succeeded.

To diagnose a refusal, record the requested step and the client's predicted and verified ticks at send time.
Compare them with the server's execution tick, sender, current step and reason for refusal. A rejection count
alone can't distinguish a busy arm from a step another player already took.

A command may also change who sees what: a hand of cards shown to everyone when its player folds, the table's cards
for the players who sat down. [Hiding state from players](visibility.md#audiences-of-several-players) has a
turn-based card table built of commands and audiences.

## Two players changing one switch

Either player can flip this switch. Send the revision shown when the player clicked. The match accepts
the first request it processes for that revision and remembers who flipped the switch. Later requests
for the same revision leave the switch where it is.

```ts
import { command, noPlayer, Simulated, type i32, type PlayerID, type Sender } from "@purrnet/cheetah";

export class RouteSwitch extends Simulated {
    revision: i32 = 0;
    diverted = false;
    lastOperator: PlayerID = noPlayer;

    @command flip(expected: i32, sender?: Sender) {
        if (expected !== this.revision) return;
        this.diverted = !this.diverted;
        this.lastOperator = sender!;
        this.revision += 1;
    }
}
```

From a button, call `route.flip(displayedRevision)`.

For a two-player test, have both players send revision 0. Wait for revision 1 on both machines
with a deadline. Check that both show the diverted route and the same operator. Send revision 0
again, then send revision 1 from the same player. The ordered requests should leave both machines
at revision 2 with the original route restored. Keep the revision increasing across round resets
so a delayed click from a previous round can't match a new one.

## Refused

- A `@command` with neither a last `sender: Sender` nor `@withOwnership` (PTS0004).
- At runtime, setting a simulated instance or static field on the page, or calling `spawn`, `findAll` or `destroy`
  there, throws PWB0015 when the line runs. The page and the match share TypeScript declarations, so these lines
  can pass both Vite and `tsc`. Read with `sim.entities(Racer)` and send a command to change the match.
