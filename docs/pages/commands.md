---
title: Commands and ownership
features: [commands-ownership]
---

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

:::unity godot-csharp
Or give the parameter a range, `[Clamp(1, 10)] int count`, and every machine holds it to that before your code reads it.
:::

:::unity
`[Sender]` comes from `PurrNet.Cheetah`. Import `PurrNet` too for `PlayerID`, even in a standalone project.
:::

:::unreal
In a Blueprint, a command is a Custom Event with a **Match Command** node right after it, where **With Sender** or
**With Ownership** is ticked. Calling the event sends it.
:::

```csharp unity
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

```gdscript godot file=racer.gd
class_name Racer
extends SimulatedIdentity

var display_name := "Player"
var taken := false
var cheers := 0
var last_cheer := 0


#@command @with_ownership   # Only the player who owns this racer may rename it
func rename(new_name: String) -> void:
	if new_name.length() == 0 or new_name.length() > 16:
		return
	display_name = new_name


#@command @sender   # Any player, and the first parameter says who
func claim(sender: int) -> void:
	if taken:
		return
	taken = true
	give_ownership(sender)


#@command @sender
func cheer(sender: int) -> void:
	cheers += 1
	last_cheer = sender
```

```csharp godot-csharp file=Racer.cs
public partial class Racer : SimulatedIdentity
{
    public string DisplayName = "Player";
    public bool Taken;
    public int Cheers;
    public PlayerID LastCheer;

    // Only the player who owns this racer may rename it
    [Command, WithOwnership]
    public void Rename(string newName)
    {
        if (newName.Length == 0 || newName.Length > 16) return;
        DisplayName = newName;
    }

    // Any player may take a racer nobody has taken
    [Command]
    public void Claim([Sender] PlayerID sender = default)
    {
        if (Taken) return;
        Taken = true;
        GiveOwnership(sender);
    }

    // Any player may cheer, and the racer keeps who did last
    [Command]
    public void Cheer([Sender] PlayerID sender = default)
    {
        Cheers++;
        LastCheer = sender;
    }
}
```

```ts web file=racer.ts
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

```cpp unreal
UCLASS()
class ARacer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FString DisplayName = TEXT("Player");
	UPROPERTY() bool bTaken = false;
	UPROPERTY() int32 Cheers = 0;
	UPROPERTY() FPlayerID LastCheer;

	// Only the player who owns this racer may rename it
	COMMAND(WithOwnership) void Rename(const FString& NewName)
	{
		if (NewName.IsEmpty() || NewName.Len() > 16) return;
		DisplayName = NewName;
	}

	// Any player may take a racer nobody has taken
	COMMAND(WithSender) void Claim(FPlayerID Sender)
	{
		if (bTaken) return;
		bTaken = true;
		GiveOwnership(Sender);
	}

	// Any player may cheer, and the racer keeps who did last
	COMMAND(WithSender) void Cheer(FPlayerID Sender)
	{
		Cheers++;
		LastCheer = Sender;
	}
};
```

:::godot
Keep the `taken` check even if you also check `owner_id`. When two claims run in one tick, both
can read the previous owner. The first claim sets `taken` immediately, so the second one sees it
and returns. For a repeatable swap, use a [revision](#two-players-changing-one-switch) instead.
:::

:::unity godot-csharp
To change something of the sender's own, take their object: `[Sender] Player buyer = null`
([A player's own object](spawning.md#a-players-own-object)).
:::

## Sending a command from this machine's code

An unowned scene object can receive a command from any player when the command takes the sender.
In the example above, the claim command checks that the racer is free before giving ownership to the sender.
After that, only its owner can rename it.

:::unity godot-csharp
What a command changes, the code after it sees. If the command sets `ready = true` and then calls a helper
with `this`, the helper sees the new value. So does a `FindAll<T>()` loop over every player: to count who is
ready, count everyone in the loop, the caller with them.
:::

:::unity godot-csharp web
Call the command from plain code as a method of the object. Leave out the sender. The call queues a request.
Read the result when the match applies it. Even a successful send can reach a handler whose game rules refuse it.
:::
:::godot
From plain GDScript, pass the method and an array of arguments to `Simulated.send_command`.
For example, use `Simulated.send_command(racer.claim, [])`. Pass `racer.claim` without parentheses
and leave the sender out of the array. The match supplies it when it runs the command.
A successful send means the request was queued. Check the match state to see whether the racer
was still free when the request arrived.
:::

:::unreal
From a widget, an input event or any other code of this machine's, send one with `SendCommand`, with the method and what it
takes. Leave out the sender: the match knows who sent it. The compiler checks the method and each value as the method takes
them. The call queues a request, so read its result once the match has run it. Calling the method itself,
`Racer->Claim(...)`, is refused in `Tick` and what it calls: it would change nothing in the match.
:::

```csharp unity
public class Hud : MonoBehaviour
{
    public Racer racer;

    public void OnRenameClicked(string text) => racer.Rename(text);
    public void OnClaimClicked() => racer.Claim();
    public void OnCheerClicked() => racer.Cheer();
}
```

```gdscript godot file=hud.gd
extends CanvasLayer

@export var racer: Racer


func _on_rename_pressed(text: String) -> void:
	Simulated.send_command(racer.rename, [text])


func _on_claim_pressed() -> void:
	Simulated.send_command(racer.claim, [])


func _on_cheer_pressed() -> void:
	Simulated.send_command(racer.cheer, [])
```

```csharp godot-csharp file=Hud.cs
public partial class Hud : CanvasLayer
{
    [Export] public Racer Racer;

    public void OnRenameClicked(string text) => Racer.Rename(text);
    public void OnClaimClicked() => Racer.Claim();
    public void OnCheerClicked() => Racer.Cheer();
}
```

```ts web file=hud.ts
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

```cpp unreal
UCLASS()
class UMatchHud : public UUserWidget
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<ARacer> Racer;

	UFUNCTION() void OnRenameClicked(const FText& Text) { Racer->SendCommand<&ARacer::Rename>(Text.ToString()); }
	UFUNCTION() void OnClaimClicked() { Racer->SendCommand<&ARacer::Claim>(); }
	UFUNCTION() void OnCheerClicked() { Racer->SendCommand<&ARacer::Cheer>(); }
};
```

:::godot
You can send from a plain script, including `_process`. In simulation, call a shared helper instead.
Calling a command there is refused with PGD0072.

For a planning phase, let ticks continue and skip combat in your tick handler while a simulated
`planning` flag is set. Players can still issue orders and undo them. Setting
[`Match.time_scale`](time-scale.md) to zero also lets commands through, but tick handlers still run
with zero scaled delta. Use `Purr.pause()` for local time travel when inspecting recorded ticks.
:::

:::web
The page calls a command on an object from `sim.entities(Racer)`, and a static one on its class, `Score.add(5)`.
Write the sender as an optional last parameter, `sender?: Sender`, so the page calls it with the values alone. Write
it `sender: Sender` where only the match calls it.

The match also supplies physics components and `PurrAnimator`. Mark those optional before the sender.
A `Simulated` parameter such as `ballot: Ballot` is a reference the caller sends. Validate it in the match.
If the command always acts on the same entity's ballot, put `cast(choice: i32)` on `Ballot` with
`@command @withOwnership` and call `entity.ballot.cast(choice)` on the page.
:::

:::unity
A `[View]` method can call a command too, and so can a PlayMode test. On an object that has no entity in the match, or
with no game running, the call sends nothing and the Console says why, once for each command.
:::

:::unity godot-csharp
`[Sender] PlayerID sender = default` goes last, after the parameters the caller passes: with `= default` plain code
leaves it out, and C# puts a parameter with a default after the others. Whatever a caller passes there isn't sent: the
match puts in the player who sent the command.
:::

:::godot-csharp
A command that plain code calls is `public` (or `internal`), and so are its class and the types it takes: a private or
protected one is refused where it is called (PGC0008).
:::

:::unreal
With `WithSender` the method's first parameter is the `FPlayerID` who sent it. A component's command is sent through it:
`Hero->Health->SendCommand<&UHealth::Refill>(5)`.
:::

A command sent while this machine is in no match, or while too many are still waiting to be sent, isn't kept for later. It's
an error that says which command and why, like `Health.Refill wasn't sent: this machine is in no match.`

## What a command can carry

:::unity
Numbers, bools, enums, a `char`, text, vectors, an entity, a simulated script or a physics component on another object
(`PurrRigidbody`, `PurrRigidbody2D`, `PurrWheelCollider`), and your game's `ScriptableObject` assets. From plain C# you can
also send a struct, a list or an array. For example, send several orders as a `List<Order>` with a public item ID
and quantity per order. Keep the elements plain. They can't contain text or another list. Maps and sets can't be sent.
:::

:::godot
Numbers, bools, `String`, vectors, a node of a simulated script (its entity), and typed arrays of plain values
(`Array[int]`, `PackedInt32Array`). An `Array[String]`, a `PackedStringArray`, and arrays or dictionaries inside each
other are refused (PGD0055).
:::

:::godot-csharp
Numbers, bools, enums, a `char`, text, `Vector2`, `Vector3`, `Quaternion`, `Color`, a `PlayerID`, an `Entity`, and a node
of a simulated class (its entity). You can send a struct with fields and auto-properties, or an ordered list or array
of plain values such as `List<int>` or `List<BuildOrder>`. Keep text and collections out of list elements.
A map or set can't be sent.
:::

:::web
Numbers, `i32`, enums (including `const enum`), booleans, `string` (and a union of texts), `Vec2`, `Vec3`, `Quat`, a player, an entity, and lists of those (not `string[]`).
You can send a struct of those values or a list of structs. A struct inside a list can't contain text or another list.
Use the enum type throughout. For example, pass `CellKind.Mirror` to a parameter of type `CellKind` and store it
in a `CellKind` field or a `CellKind[]`. An `i32` takes an enum's value as its number, as in TypeScript.
A `Map` or a `Set` can't be sent.
:::

:::unreal
Numbers, `bool`, enums, `FString`, vectors, rotations, colors, an `FPlayerID`, a simulated Actor, a `USTRUCT` of yours with those,
and a `TArray` of them, in the struct too: several orders as a `TArray<FOrder>`, each with an item and how many. What's in a
`TArray` can't contain text or another `TArray`. A `TMap` and a `TSet` can't be sent.
:::

Use [input](input.md) for a held control such as throttle. The match samples it every tick.
For a discrete action such as switching tracks, send one command when the player presses the button.
For voice chat or a cursor, which no rule of the game depends on, send a [packet](packets.md).

You can send many commands at once, like one for each object a player places from a blueprint. They all arrive, in
the order you sent them: the match runs up to 16 of a player's commands in a channel each tick, and the rest wait
their turn. A command is refused, with a message, once 4,096 are waiting in its channel, which only code that sends
without stopping gets to. A headless test can run hundreds of frames between ticks, so have it send a request once
and wait for its result in the match, with a timeout.

:::unity godot-csharp
**Two commands can run in the same tick.** If the first calls `AddComponent(new Note { ... })`,
it can use the note at once, but the rest of the match has it from the end of that tick. A second
command can run in order and still find no note with `TryGetComponent`. For an immediate purchase, calculate the remaining balance
before adding the note. For a separate purchase, wait until the note exists and check it again
in the purchase handler.
:::

## Who runs a command

The server runs every command. A player's machine runs it too when it can see what the command works on: the object
it is called on, the objects you pass to it, and the parts of them that its code uses. If you don't
[hide anything](visibility.md), that is every player.

A player who can't see one of those doesn't receive the command, or the values it was called with. They receive what
it changed, on the objects they can see. So a card kept in a part only its owner sees needs nothing more: the command
that picks it uses that part, and stays between the owner and the server
([the card table](visibility.md#audiences-of-several-players)).

This one uses nothing hidden, but what it is called with is private. {{secret-mark}} keeps it on the server, whatever
its code uses:

```csharp unity file=Referee.cs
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

```gdscript godot file=referee.gd
class_name Referee
extends SimulatedIdentity

var reports := 0    # everyone sees how many there were


#@command @sender @secret   # No other player learns who was reported
func report(sender: int, player: int) -> void:
	if player != sender:
		reports += 1
```

```csharp godot-csharp file=Referee.cs
public partial class Referee : SimulatedIdentity
{
    public int Reports;    // everyone sees how many there were

    // No other player learns who was reported
    [Command, Secret]
    public void Report(PlayerID player, [Sender] PlayerID sender = default)
    {
        if (player != sender) Reports++;
    }
}
```

```ts web file=referee.ts
import { command, secret, Simulated, type i32, type PlayerID, type Sender } from "@purrnet/cheetah";

export class Referee extends Simulated {
    reports: i32 = 0;    // everyone sees how many there were

    // No other player learns who was reported
    @command @secret report(player: PlayerID, sender?: Sender) {
        if (player !== sender) this.reports += 1;
    }
}
```

```cpp unreal file=Referee.h
UCLASS()
class AReferee : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Reports = 0;    // everyone sees how many there were

	// No other player learns who was reported
	COMMAND(WithSender, Secret) void Report(FPlayerID Sender, FPlayerID Player)
	{
		if (Player != Sender) Reports++;
	}
};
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

```csharp unity file=RouteSwitch.cs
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

```gdscript godot file=route_switch.gd
class_name RouteSwitch
extends SimulatedIdentity

var revision := 0
var diverted := false
var last_operator := 0
var stale_requests := 0


#@command @sender
func flip(sender: int, expected: int) -> void:
	if expected != revision:
		stale_requests += 1
		return
	diverted = not diverted
	last_operator = sender
	revision += 1
```

```csharp godot-csharp file=RouteSwitch.cs
public partial class RouteSwitch : SimulatedIdentity
{
    public int Revision;
    public bool Diverted;
    public PlayerID LastOperator;

    [Command]
    public void Flip(int expected, [Sender] PlayerID sender = default)
    {
        if (expected != Revision) return;
        Diverted = !Diverted;
        LastOperator = sender;
        Revision++;
    }
}
```

```ts web file=route-switch.ts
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

```cpp unreal file=RouteSwitch.h
UCLASS()
class ARouteSwitch : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Revision = 0;
	UPROPERTY() bool bDiverted = false;
	UPROPERTY() FPlayerID LastOperator;

	COMMAND(WithSender) void Flip(FPlayerID Sender, int32 Expected)
	{
		if (Expected != Revision) return;
		bDiverted = !bDiverted;
		LastOperator = Sender;
		Revision++;
	}
};
```

:::unity godot-csharp
From a button, call `route.Flip(displayedRevision)`.
:::
:::godot
Put one unowned `RouteSwitch` on the board. Attach this plain script to a `Button` and assign the
switch to `route`. Both operators use the same button on their own screen.

```gdscript godot file=route_button.gd
extends Button

@export var route: RouteSwitch
var displayed_revision := 0


func _process(_delta: float) -> void:
	displayed_revision = route.revision
	text = "Flip %s | revision %d | last operator %d | stale requests %d" % [
		"diverted" if route.diverted else "straight",
		displayed_revision, route.last_operator, route.stale_requests]


func _pressed() -> void:
	if not Simulated.send_command(route.flip, [displayed_revision]):
		push_error("Could not send the switch request")
```

`true` means the request was sent. The match decides whether to accept it. If both operators send
revision 0 and player 2's request runs first, the board shows the diverted route, revision 1 and
last operator 2. Once player 1's request runs, only `stale_requests` changes to 1. This counter is
shared across the board. It counts refusals for either operator.
:::
:::web
From a button, call `route.flip(displayedRevision)`.
:::

:::unreal
From a button, call `Route->SendCommand<&ARouteSwitch::Flip>(DisplayedRevision)`.
:::

For a two-player test, have both players send revision 0. Wait for revision 1 on both machines
with a deadline. Check that both show the diverted route and the same operator. Send revision 0
again, then send revision 1 from the same player. The ordered requests should leave both machines
at revision 2 with the original route restored. Keep the revision increasing across round resets
so a delayed click from a previous round can't match a new one.

## Refused

:::unity godot-csharp
- A `[Command]` with neither `[Sender]` nor `[WithOwnership]` (PCS0036). The quick fix adds
  `[Sender] PlayerID sender = default`.
:::

:::unity
- Plain C# that writes a match field, or that calls a helper which does (PCS0506, at the call): make the write a
  `[Command]` and call it there, or make the field `[Local]` if only this machine needs it.
- A Button's OnClick (or another event of Unity's own) wired in the Inspector to a method that changes the match. The
  build names the button, its scene and the method: wire a `[Command]`.
:::

:::godot
- `#@command` with neither `@sender` nor `@with_ownership` (PGD0097).
- `@rpc` on a simulated script (PGD0096): write `#@command` above the function instead.
- A signal connected in the editor (the Node dock) to a function that changes the match (PGD0099, at the scene). Connect a
  function that calls `Simulated.send_command`, or, for a touch, write `#@on(body_entered)` above it.
:::

:::godot-csharp
- Godot's `[Rpc]` on a simulated class (PGC0005): write a `[Command]`.
- `SetMultiplayerAuthority(...)` in simulated code (PGC0004): use `GiveOwnership(player)` and `RemoveOwnership()`.
- A signal connected in the editor (the Node dock) to a method that changes the match, or straight to a `[Command]`
  (PCS0506, at the scene): only a call in C# sends one. Connect a plain method that calls the `[Command]`.
:::

:::web
- A `@command` with neither a last `sender: Sender` nor `@withOwnership` (PTS0004).
- At runtime, setting a simulated instance or static field on the page, or calling `spawn`, `findAll` or `destroy`
  there, throws PWB0015 when the line runs. The page and the match share TypeScript declarations, so these lines
  can pass both Vite and `tsc`. Read with `sim.entities(Racer)` and send a command to change the match.
:::

:::unreal
- A `COMMAND()` with neither `WithSender` nor `WithOwnership` (PUE0003).
- A write of a match field in `Tick` or an `ON(..., Local)` method (PUE0006): send a command.
- A Blueprint that isn't simulated, such as a widget, a Player Controller or a level's, that sets a simulated class's
  variable or calls a function of its that changes the match (PUE0006, on the node). In the simulated Blueprint, put a
  Match Command node after a Custom Event, and call that event.
- Unreal's own `UFUNCTION(Server, Reliable)` on a simulated class: write a `COMMAND`.
:::
