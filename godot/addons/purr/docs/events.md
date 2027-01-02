<!-- Written by the framework's docs tool from its shared page events.md: edit that page and write it again, not this file. -->

# Events

An event is something that happens in the match: a hit, a round that ends. Simulated code sends it, to one entity or
to the whole match, with the values it carries. Its handlers hear it in the match, on every machine, at the end of the
tick it was sent in.

```gdscript
class_name Player
extends SimulatedIdentity

signal hit(damage: int, from: Vector3)

var hp := 3
var home := Vector3.ZERO


#@on(spawned)
func _placed() -> void:
	home = position


#@on(hit)   # in the match: every machine agrees on the health
func _hurt(damage: int, _from: Vector3) -> void:
	hp -= damage
	if hp > 0:
		return
	hp = 3
	position = home
```

Something sends it to the entity it happens to:

```gdscript
class_name Spikes
extends SimulatedIdentity

var reach := 1.0


#@simulate
func _prick(_delta: float) -> void:
	for player: Player in Simulated.find_all(Player):
		if player.position.distance_to(position) < reach:
			player.hit.emit(1, position)               # to that player
```

- **An event** carries what a field holds: numbers, bools, enums, vectors, text, a reference to an entity.
- **Sent to an entity**, it is heard by the handlers of that entity's scripts. One that is destroyed no longer hears what is
  sent to it after that: when an entity tells itself of its end, send the event first and destroy it on the next line.
- **Heard at the end of the tick**, after every per-tick method ran, on every machine alike. What a handler changes is
  the match's, rolled back and checked as any field.

A signal declared on a simulated script is one of the match's events. Write `#@on(hit)` on the line above the function
that handles it, which takes the signal's values, each typed. Emit it on the node it's sent to:
`player.hit.emit(1, position)`.

A signal of one name is one event of the match, so two unrelated scripts can't both have a signal of one name with
different parameters: give them different names. Godot warns of a signal that only other scripts emit, as most of these
are, so the addon turns that warning off when it sets your project up (`debug/gdscript/warnings/unused_signal`).

## To the whole match

An event sent to the whole match reaches every script that has a handler for it.

The whole match's signals live in a script that extends `SimulatedEvents`, added as an autoload (**Project Settings >
Globals > Autoload**, here named `Events`). Simulated code reaches its signals alone: its fields and functions stay
this machine's.

```gdscript
extends SimulatedEvents

signal round_over(number: int)
signal match_restarted
```

```gdscript
class_name Arena
extends SimulatedIdentity

var rounds := 0
var time_left := 60.0


#@simulate
func _count(delta: float) -> void:
	time_left -= delta
	if time_left > 0.0:
		return
	time_left = 60.0
	Events.round_over.emit(rounds + 1)                # to the whole match


#@on(Events.round_over)
func _begin(number: int) -> void:
	rounds = number
```

A handler of `Simulated.player_joined`, `Simulated.player_left` or a whole match's signal isn't one node's: it runs
once for every node of the script that has it, and each time it reads and changes that node as the node's own
handlers do: its fields (its own and those it inherits), its place and turn, its body, its parent. It may also read
and change other nodes, spawn nodes and give them owners, and free itself.

It may `await` too, and goes on as that node's: the wait ends if the node is freed.

```gdscript
class_name Ball
extends SimulatedIdentity

signal sent_home

var home := Vector3.ZERO


# For every ball. It may move itself here, but it waits first, so it tells itself
#@on(Events.match_restarted)
func _on_match_restarted() -> void:
	await get_tree().create_timer(1.0).timeout
	sent_home.emit()


# One ball's own handler, a second later
#@on(sent_home)
func _on_sent_home() -> void:
	position = home
	Simulated.snap(self)
```

## Built-in events

The match sends its own events: an entity made and destroyed, shown and hidden on this machine, a player joining and
leaving, bodies touching.

| Signal | When |
|---|---|
| `early_spawned` | The entity is made, before its first tick |
| `spawned` | Then, once every `early_spawned` of what was made with it has run |
| `destroyed` | The entity is destroyed |
| `shown`, `hidden` | This machine starts showing it (made, or there as it joined) / stops without its destruction (a rollback took it back). With `@local` only |
| `Simulated.player_joined`, `Simulated.player_left` | A player (the handler's `int`) joined or left. A join's handler may take a second parameter, `rejoined: bool`: whether they [were here before](#a-player-who-comes-back) |
| `body_entered`, `body_exited` | On an area: a body comes in or goes out (see [Physics](physics.md)) |
| `agent.target_reached`, `agent.navigation_finished` | A node's [agent](navigation.md#an-agent) came to its target, or to the end of its path |

A tick has a mark of its own, `#@simulate`. `early_spawned` is the match's alone: `#@on(early_spawned) @local` is refused
(`PGD0097`), as is `#@on(shown)` or `#@on(hidden)` with no `@local`.

**A plain script**, such as a menu's, isn't simulated, so none of these reach it. `Session` tells it who joined and left:
[Show who is in the match](network.md#show-who-is-in-the-match).

### A player who comes back

A player who left, or whose connection was lost, joins again when they come back. `rejoined`, the second parameter of a `player_joined` handler, says so:

- **True**: this player was in this match before. After a [checkpoint](saved.md#who-comes-back-to-a-saved-match) is loaded,
  it's true for every player number the saved match had seen.
- **False**: someone new, also where a full match gave them the number of a player who left long ago. Start over what
  you keep for each player, such as a score.
- **False** as a scene opens and its objects hear the players already in the match: nobody left.

Whether they still have a body is another question, since your game may have removed it as they left. Look for it:

```gdscript
class_name Lobby
extends SimulatedIdentity

@export var player_scene: PackedScene
var scores: Dictionary[int, int] = {}


#@on(Simulated.player_joined)
func _joined(player: int, rejoined: bool) -> void:
	if not rejoined:
		scores[player] = 0                     # someone new
	for body: Runner in Simulated.find_all(Runner):
		if body.owner_id == player:
			return                             # they still have their body

	var made := player_scene.instantiate() as Runner
	made.give_ownership(player)
	add_sibling(made)
```

A player is known by the run of the game they joined with. One who closes the game and starts it again comes back as
someone new, unless your game [checks who joins](who-joins.md): the same account is the same player.

## On this machine

The same event can start an effect on this machine: a function with `#@on(<signal>) @local` above it hears it as this machine predicted the tick,
and a function with `#@on(<signal>) @local @verified` above it once the server confirmed it. A field that changes has handlers of its own. Both are in
[What only this machine shows](views.md), with its "Reacting when a field changes".

| Handler | Runs | For |
|---|---|---|
| In the match | On every machine, in the match | Rules: health, score, spawning |
| function with `#@on(<signal>) @local` above it | On this machine, at once | Effects that should feel instant |
| function with `#@on(<signal>) @local @verified` above it | On this machine, once the server confirmed it | What must never be wrong: a "you won" screen, an achievement |

A confirmed event can arrive without a predicted one. For example, your machine may predict
that a remote musician pressed no keys, then hear the chord only when the server confirms the tick.
If you want immediate feedback for your own notes and one sound for each remote chord, play
your own notes on prediction and other players' chords on confirmation. Include the player
in the event so each handler can tell which sounds to play.

**A machine that falls behind still hears the confirmed ones,** each once and in order, for as long as it stays in the
match ([timeout](settings.md)). Where a player or a server runs the match, one that skips more than about four seconds of
it hears the latest 64 KB of them at most, and its log says how many were left out. The predicted ones it skipped aren't
heard.

A player who joins hears nothing that was sent before, and neither does one who was dropped and comes back. Show what
lasts, such as the score or who won, from a field.

**In a web build, a tab in the background hears its events late.** The match goes on, but the browser stops the frames your
scripts run in. When the player comes back, the handlers hear what happened meanwhile, in order and all in one frame. Only the
latest 1024 events are kept, and the browser's console says how many were lost. So keep what must be right after a break, such
as the score or whose turn it is, in a field, and show it from there. Events are for what matters as it happens.

A `static var` watched in the match with `#@on_changed(...)` is the whole match's: its function runs once for every
node of the script, and may do what a handler of a whole match's signal does (To the whole match, above).

Plain code, a HUD or a sound player, hears the match's events too, as predicted or once confirmed:

```gdscript
extends Control

@export var target: Player


func _ready() -> void:
	Simulated.local(target.hit, _flash)                         # what is sent to target, at once
	Simulated.verified(Events.round_over, _banner)              # the whole match's, once confirmed
	Simulated.local(Simulated.player_joined, _welcome)


func _flash(_damage: int, _from: Vector3) -> void:
	pass


func _banner(_number: int) -> void:
	pass


func _welcome(_player: int) -> void:
	pass
```
