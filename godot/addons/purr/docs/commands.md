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

```gdscript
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

Keep the `taken` check even if you also check `owner_id`. When two claims run in one tick, both
can read the previous owner. The first claim sets `taken` immediately, so the second one sees it
and returns. For a repeatable swap, use a [revision](#two-players-changing-one-switch) instead.

## Sending a command from this machine's code

An unowned scene object can receive a command from any player when the command takes the sender.
In the example above, the claim command checks that the racer is free before giving ownership to the sender.
After that, only its owner can rename it.

From plain GDScript, pass the method and an array of arguments to `Simulated.send_command`.
For example, use `Simulated.send_command(racer.claim, [])`. Pass `racer.claim` without parentheses
and leave the sender out of the array. The match supplies it when it runs the command.
A successful send means the request was queued. Check the match state to see whether the racer
was still free when the request arrived.

```gdscript
extends CanvasLayer

@export var racer: Racer


func _on_rename_pressed(text: String) -> void:
	Simulated.send_command(racer.rename, [text])


func _on_claim_pressed() -> void:
	Simulated.send_command(racer.claim, [])


func _on_cheer_pressed() -> void:
	Simulated.send_command(racer.cheer, [])
```

You can send from a plain script, including `_process`. In simulation, call a shared helper instead.
Calling a command there is refused with PGD0072.

For a planning phase, let ticks continue and skip combat in your tick handler while a simulated
`planning` flag is set. Players can still issue orders and undo them. Setting
[`Match.time_scale`](time-scale.md) to zero also lets commands through, but tick handlers still run
with zero scaled delta. Use `Purr.pause()` for local time travel when inspecting recorded ticks.

A command sent while this machine is in no match, or while too many are still waiting to be sent, isn't kept for later. It's
an error that says which command and why, like `Health.Refill wasn't sent: this machine is in no match.`

## What a command can carry

Numbers, bools, `String`, vectors, a node of a simulated script (its entity), and typed arrays of plain values
(`Array[int]`, `PackedInt32Array`). An `Array[String]`, a `PackedStringArray`, and arrays or dictionaries inside each
other are refused (PGD0055).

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

```gdscript
class_name Referee
extends SimulatedIdentity

var reports := 0    # everyone sees how many there were


#@command @sender @secret   # No other player learns who was reported
func report(sender: int, player: int) -> void:
	if player != sender:
		reports += 1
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

```gdscript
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

Put one unowned `RouteSwitch` on the board. Attach this plain script to a `Button` and assign the
switch to `route`. Both operators use the same button on their own screen.

```gdscript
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

For a two-player test, have both players send revision 0. Wait for revision 1 on both machines
with a deadline. Check that both show the diverted route and the same operator. Send revision 0
again, then send revision 1 from the same player. The ordered requests should leave both machines
at revision 2 with the original route restored. Keep the revision increasing across round resets
so a delayed click from a previous round can't match a new one.

## Refused

- `#@command` with neither `@sender` nor `@with_ownership` (PGD0097).
- `@rpc` on a simulated script (PGD0096): write `#@command` above the function instead.
- A signal connected in the editor (the Node dock) to a function that changes the match (PGD0099, at the scene). Connect a
  function that calls `Simulated.send_command`, or, for a touch, write `#@on(body_entered)` above it.
