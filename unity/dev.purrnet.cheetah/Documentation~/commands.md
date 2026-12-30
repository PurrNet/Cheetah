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

Or give the parameter a range, `[Clamp(1, 10)] int count`, and every machine holds it to that before your code reads it.

`[Sender]` comes from `PurrNet.Cheetah`. Import `PurrNet` too for `PlayerID`, even in a standalone project.

```csharp
using PurrNet;
using PurrNet.Cheetah;

public partial class Racer : SimulatedIdentity
{
    public string displayName = "Player";
    public bool taken;
    public int cheers;
    public PlayerID lastCheer;

    // Only the player who owns this racer may rename it
    [Command, WithOwnership]
    public void Rename(string newName)
    {
        if (newName.Length == 0 || newName.Length > 16) return;
        displayName = newName;
    }

    // Any player may take a racer nobody has taken
    [Command]
    public void Claim([Sender] PlayerID sender = default)
    {
        if (taken) return;
        taken = true;
        GiveOwnership(sender);
    }

    // Any player may cheer, and the racer keeps who did last
    [Command]
    public void Cheer([Sender] PlayerID sender = default)
    {
        cheers++;
        lastCheer = sender;
    }
}
```

To change something of the sender's own, take their object: `[Sender] Player buyer = null`
([A player's own object](spawning.md#a-players-own-object)).

## Sending a command from this machine's code

An unowned scene object can receive a command from any player when the command takes the sender.
In the example above, the claim command checks that the racer is free before giving ownership to the sender.
After that, only its owner can rename it.

What a command changes, the code after it sees. If the command sets `ready = true` and then calls a helper
with `this`, the helper sees the new value. So does a `FindAll<T>()` loop over every player: to count who is
ready, count everyone in the loop, the caller with them.

Call the command from plain code as a method of the object. Leave out the sender. The call queues a request.
Read the result when the match applies it. Even a successful send can reach a handler whose game rules refuse it.

```csharp
public class Hud : MonoBehaviour
{
    public Racer racer;

    public void OnRenameClicked(string text) => racer.Rename(text);
    public void OnClaimClicked() => racer.Claim();
    public void OnCheerClicked() => racer.Cheer();
}
```

A `[View]` method can call a command too, and so can a PlayMode test. On an object that has no entity in the match, or
with no game running, the call sends nothing and the Console says why, once for each command.

`[Sender] PlayerID sender = default` goes last, after the parameters the caller passes: with `= default` plain code
leaves it out, and C# puts a parameter with a default after the others. Whatever a caller passes there isn't sent: the
match puts in the player who sent the command.

A command sent while this machine is in no match, or while too many are still waiting to be sent, isn't kept for later. It's
an error that says which command and why, like `Health.Refill wasn't sent: this machine is in no match.`

## What a command can carry

Numbers, bools, enums, a `char`, text, vectors, an entity, a simulated script or a physics component on another object
(`PurrRigidbody`, `PurrRigidbody2D`, `PurrWheelCollider`), and your game's `ScriptableObject` assets. From plain C# you can
also send a struct, a list or an array. For example, send several orders as a `List<Order>` with a public item ID
and quantity per order. Keep the elements plain. They can't contain text or another list. Maps and sets can't be sent.

Use [input](input.md) for a held control such as throttle. The match samples it every tick.
For a discrete action such as switching tracks, send one command when the player presses the button.
For voice chat or a cursor, which no rule of the game depends on, send a [packet](packets.md).

You can send many commands at once, like one for each object a player places from a blueprint. They all arrive, in
the order you sent them: the match runs up to 16 of a player's commands in a channel each tick, and the rest wait
their turn. A command is refused, with a message, once 4,096 are waiting in its channel, which only code that sends
without stopping gets to. A headless test can run hundreds of frames between ticks, so have it send a request once
and wait for its result in the match, with a timeout.

**Two commands can run in the same tick.** If the first calls `AddComponent(new Note { ... })`,
it can use the note at once, but the rest of the match has it from the end of that tick. A second
command can run in order and still find no note with `TryGetComponent`. For an immediate purchase, calculate the remaining balance
before adding the note. For a separate purchase, wait until the note exists and check it again
in the purchase handler.

## Who runs a command

The server runs every command. A player's machine runs it too when it can see what the command works on: the object
it is called on, the objects you pass to it, and the parts of them that its code uses. If you don't
[hide anything](visibility.md), that is every player.

A player who can't see one of those doesn't receive the command, or the values it was called with. They receive what
it changed, on the objects they can see. So a card kept in a part only its owner sees needs nothing more: the command
that picks it uses that part, and stays between the owner and the server
([the card table](visibility.md#audiences-of-several-players)).

This one uses nothing hidden, but what it is called with is private. `[Secret]` keeps it on the server, whatever
its code uses:

```csharp
using PurrNet;
using PurrNet.Cheetah;

public partial class Referee : SimulatedIdentity
{
    public int reports;    // everyone sees how many there were

    // No other player learns who was reported
    [Command, Secret]
    public void Report(PlayerID player, [Sender] PlayerID sender = default)
    {
        if (player != sender) reports++;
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

```csharp
using PurrNet;
using PurrNet.Cheetah;

public partial class RouteSwitch : SimulatedIdentity
{
    public int revision;
    public bool diverted;
    public PlayerID lastOperator;

    [Command]
    public void Flip(int expected, [Sender] PlayerID sender = default)
    {
        if (expected != revision) return;
        diverted = !diverted;
        lastOperator = sender;
        revision++;
    }
}
```

From a button, call `route.Flip(displayedRevision)`.

For a two-player test, have both players send revision 0. Wait for revision 1 on both machines
with a deadline. Check that both show the diverted route and the same operator. Send revision 0
again, then send revision 1 from the same player. The ordered requests should leave both machines
at revision 2 with the original route restored. Keep the revision increasing across round resets
so a delayed click from a previous round can't match a new one.

## Refused

- A `[Command]` with neither `[Sender]` nor `[WithOwnership]` (PCS0036). The quick fix adds
  `[Sender] PlayerID sender = default`.

- Plain C# that writes a match field, or that calls a helper which does (PCS0506, at the call): make the write a
  `[Command]` and call it there, or make the field `[Local]` if only this machine needs it.
- A Button's OnClick (or another event of Unity's own) wired in the Inspector to a method that changes the match. The
  build names the button, its scene and the method: wire a `[Command]`.
