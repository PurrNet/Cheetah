<!-- Written by the framework's docs tool from its shared page visibility.md: edit that page and write it again, not this file. -->

# Hiding state from players

What a player's machine receives, a cheater can read. `Visibility` keeps an object, or one part of its data, from
being sent to the players who shouldn't have it: cards in a hand, a spy's intel, an enemy team's base. The server
leaves hidden state out of the data it sends. A guest can still calculate anything derived from public
state and shared simulation code. See [predicting without a secret](#predicting-without-a-secret).

First say who may see, with an `Audience`: everyone, nobody, one player, or a list of players. Then give it to what you
hide.

Publishing a component reveals every field in it. If you publish a score, keep the card that earned it
in a separate private component. Check what the points themselves reveal, too. A perfect score against
a public target can identify the card even when you never send its value.

The fixed codes below make it easy to check who receives a component. Anyone with the game can read
a constant. For a private value supplied during play, see [the card table](#audiences-of-several-players).

## One part of an object

```gdscript
class_name SpyAgent
extends SimulatedIdentity

var vault_code := 7331
```

The object itself is still seen by everyone: only that part is hidden. An `Audience` is `All`, `None`, `Only(player)`
or `From(players)`, and `Add`, `Remove` and `Contains` change and read one you made.

On `PlayerLeft`, remove the departing player from private audiences or destroy their private
objects. Otherwise the next player assigned that number could receive the previous player's hand.
To restore a hand on reconnect, first check the account as described in
[When a player number is reused](who-joins.md#when-a-player-number-is-reused).

In GDScript they are `Audience.all`, `Audience.none`, `Audience.only(player)` and `Audience.from(players)`, with `add`,
`remove` and `contains`. `Visibility.reset_component(agent, SpyAgent)` clears the script's rule. The node's group still applies.

You can call `Visibility.set_group(lot, group)` before `add_child(lot)`. For individual components,
call `Visibility.set_component` or `Visibility.reset_component` in the new node's `spawned` handler.
It runs before the first update goes to players. For example, a lot can hide its weight with
`Visibility.set_component(self, Weight, Audience.none)`. A separate system can use the spawned
node as the first argument, as in `SpyVisibility` below. Set the rule here, but leave private
values unset until the server deals them. See [Secrets at spawn](#secrets-at-spawn).

For a HUD, connect to `Purr.frame_shown` and check each entry in `packet.entities`. For example,
on a public auction lot with separate price and cost components, `row.components.has("AskPrice")`
tells you whether to display `row.components["AskPrice"]["coins"]` this frame. Check
`row.components.has("BaseCost")` separately. Read text from the same row. If `AskPrice` has a
`String` field named `note`, `row.components["AskPrice"]["note"]` gives you its current text.
For an `Array[int]` field named `readers`, `row.components["AskPrice"]["readers"]` gives you a
`PackedInt32Array` of the current elements, including any trailing zeros. An empty array still
belongs to a visible component. Clear the display when its component or the whole entity is absent.
Other list types and maps still expose raw handles in these rows. Comparing those handles
cannot tell you whether the contents changed.

`Simulated.find_all(AskPrice)` can still find the scene node when the price is hidden. The node
can hold its initial value or the last price the player saw before losing access. Revoking access
stops future updates. It cannot erase information already delivered.

Save `SpyVisibility` in its own script. It runs for each spy when it spawns. You don't need to attach it
to a node.

```gdscript
class_name SpyVisibility
extends SimulatedSystem


#@on(SpyAgent.spawned)
static func _hide(agent: SpyAgent) -> void:
	Visibility.set_component(agent, SpyAgent, Audience.only(agent.owner_id))
```

Keeping the class argument outside `SpyAgent` avoids a [Godot 4.7.2 shutdown crash](testing.md)
on Windows.

## Whole objects, shared by a group

A group hides whole objects from everyone outside it. Many objects share one group, and changing who is in the group
changes it for all of them at once.

```gdscript
class_name Vault
extends SimulatedIdentity

@export var clue_scene: PackedScene
var clues: VisibilityGroup


#@on(spawned)
func _begin() -> void:
	clues = Visibility.create_group(Audience.none)   # nobody sees the clues yet
	var clue := clue_scene.instantiate() as VaultClue
	clue.code = 7331
	Visibility.set_group(clue, clues)               # before add_child
	add_child(clue)


#@command @sender
func unlock(sender: int) -> void:
	Visibility.update_group(clues, Audience.only(sender))


#@command @sender
func lock(_sender: int) -> void:
	Visibility.update_group(clues, Audience.none)
```

Each clue hears it when this machine starts or stops receiving it, in a function with `#@on(<signal>) @local` above it:

```gdscript
class_name VaultClue
extends SimulatedIdentity

var code := 0


#@on(shown) @local   # this machine starts receiving it
func _appear() -> void:
	($Found as AudioStreamPlayer3D).play()


#@on(hidden) @local   # ...and stops
func _vanish() -> void:
	($Found as AudioStreamPlayer3D).stop()
```

A part of an object can use a group too, in place of an `Audience`. Destroying a group
(`Visibility.DestroyGroup(group)`) leaves what still uses it hidden, never shown to everyone.

`Visibility.destroy_group(group)` in GDScript.

## Changing who sees

Change who may see whenever the match needs, from any simulated code: a command, an event, a tick.

```gdscript
class_name Dossier
extends SimulatedIdentity

var code := 1234


#@on(spawned)
func _begin() -> void:
	Visibility.set_component(self, Dossier, Audience.only(owner_id))


#@command @with_ownership
func share() -> void:
	Visibility.set_component(self, Dossier, Audience.all)   # everyone receives it from now on
```

## Audiences of several players

An audience of some players is made from a list of them. An audience is a value: one you keep grows and shrinks with
`Add` and `Remove`, and after changing it you hand it back to the group or the part it is for, and the change reaches
the players on the next tick.

Each player secretly chooses one card from their own deck, then reveals it. Only seated players see
the table's cards. Spawn each seat with its player as owner. Call the choice command from the player's
UI, then the reveal command when they're ready. The server rejects a second choice.

The choice stays between the server and the player who makes it, because the
[command](commands.md#who-runs-a-command) that makes it uses a part the other guests can't see. They receive no
card value until reveal. The host can always read it. Keep the choice out of shared inputs and predicted
ticks, including spawn handlers. A guest can repeat a deal made from shared [random numbers](random.md).

```gdscript
class_name Seat
extends SimulatedIdentity

var card := 0


#@on(spawned)
func _hide_card() -> void:
	Visibility.set_component(self, Seat, Audience.only(owner_id))   # the player in this seat alone


#@command @with_ownership
func choose(value: int) -> void:
	if card == 0 and value >= 1 and value <= 52:
		card = value


#@command @with_ownership
func reveal() -> void:
	if card == 0:
		return
	Visibility.set_component(self, Seat, Audience.all)              # everyone sees the card
```

The table, which deals the turns and shows its cards to whoever sat down:

```gdscript
class_name Table
extends SimulatedIdentity

var seated: Array[int] = []
var turn := 0                                       # whose turn: an index into seated
var cards: VisibilityGroup


#@on(spawned)
func _open() -> void:
	cards = Visibility.create_group(Audience.none)


#@command @sender
func sit_down(sender: int) -> void:
	if seated.has(sender):
		return
	seated.append(sender)
	Visibility.update_group(cards, Audience.from(seated))   # the table's cards, for everyone seated


#@command @sender
func end_turn(sender: int) -> void:
	if seated.is_empty() or seated[turn] != sender:
		return                                      # only the player whose turn it is
	turn = (turn + 1) % seated.size()
```

A kept audience does the same a player at a time: made from the list once, a player who stands up is taken out of it
with `Remove` and one who sits down put in with `Add`, and the audience is handed back to the group after each change.
A command that changes who sees what [runs on the server alone](commands.md#who-runs-a-command), so nobody learns more
from it than the audience lets them.

## Hidden by line of sight

A node that is being spawned can be given its group before `add_child`, so nobody outside it ever receives it. Keep
the group in a field of the node, to change it later. Here each hider is its own player's alone as it spawns:

```gdscript
class_name HideArena
extends SimulatedIdentity

@export var hider_scene: PackedScene


#@on(Simulated.player_joined)
func _on_player_joined(player: int) -> void:
	for theirs: Hider in Simulated.find_all(Hider):
		if theirs.owner_id == player:
			return   # they came back, and still have it

	var body := hider_scene.instantiate() as Hider
	body.give_ownership(player)
	body.group = Visibility.create_group(Audience.only(player))
	Visibility.set_group(body, body.group)
	add_child(body)
```

Each tick, a hider works out who can see it: its own player, and every seeker with nothing between them. Only those
receive it, so a seeker's machine has no position of a hider behind a wall to cheat with.

```gdscript
class_name Hider
extends SimulatedCharacterBody3D

var group: VisibilityGroup


#@simulate
func _sight(_delta: float) -> void:
	var seen_by := Audience.only(owner_id)
	var space := get_world_3d().direct_space_state
	for seeker: Seeker in Simulated.find_all(Seeker):
		var hit := space.intersect_ray(PhysicsRayQueryParameters3D.create(seeker.global_position, global_position))
		if not hit.is_empty() and hit.collider == self:
			seen_by.add(seeker.owner_id)
	Visibility.update_group(group, seen_by)
```

A seeker is a character of its own, owned by its player:

```gdscript
class_name Seeker
extends SimulatedCharacterBody3D
```

On a machine that can no longer see it, the hider is hidden, and it comes back when it's seen again: draw that in functions
with `#@on(hidden) @local` and `#@on(shown) @local` above them.

## Predicting without a secret

A guest can run a join handler before receiving the server's correction. If that handler deals both
players' cards from shared inputs, the guest can create both hands locally, even when the server sends
only one. Filtering the HUD cannot make that deal private. Keep private decisions on the server: deal in a
[command](commands.md#who-runs-a-command) marked `@secret`, which runs only there. Another option is to place the
dealer in a group with no audience **before** guests join and deal only where the dealer is present. For
unpredictable outcomes, keep the source of the secret off the guest as well. A shared random sequence
can be reproduced locally.

### Secrets at spawn

An existing guest can predict `Simulated.player_joined` and the new member's `spawned` handlers.
Even after `Visibility.set_component(member, Recipe, Audience.only(member.owner_id))`, a call to
`randi_range` there can give the observer the owner's exact recipe.

Start the recipe empty. Set its audience in `spawned`. Once the owner sees their member, send an
ownership-checked command as in [the card table](#audiences-of-several-players). Check and set a
`drawn` flag before emitting a signal to the systems that fill the recipe and purse. This keeps
the deal out of guest prediction. Use a private source for values players must never guess from
the shared random sequence.

Test with two guests joining close together. Watch `Purr.frame_shown` from the first frame and
check each other member's `row.components`. A predicted row can contain the empty components
before the correction removes them. Check for private values even on that first frame. A scene
node can retain a predicted value after the component disappears from the packet.

A hidden component is absent from the match data sent to that client. Test for it before reading it. A missing reserve price doesn't
mean the reserve is zero. Keep the public auction clock running everywhere, calculate the sale where the
reserve exists, and announce the result on a [verified event](events.md).

Keep the presence check close to the work that needs the secret. For example, if only the hacker sees a laser
grid, skipping the whole tick when the grid is missing also skips the thief's public movement and timers.
Run those independently. Let the grid decide whether to raise the alarm and expose only the intended result.
Every public change that depends on a secret can cost a correction on a machine without it.

Code that waits runs on the machines of the players who can see its object, also for a guest who joins or sees the
object while it waits ([who runs code that waits](coroutines.md#who-runs-code-that-waits)).

In the network status, **repairs** counts corrections applied to a player's projection. One repair can cover
several ticks. **Ticks run again** (`againTicks` or `again_ticks`) counts prediction work repeated after
corrections or wrong guesses. Both can grow with zero **world resends** (replacement worlds) and zero
**resyncs** (recovery from a full-world hash mismatch). If one role repeats far more ticks, look for public
work behind a check for a component that role lacks.

A correction holds only what came out otherwise on that guest's machine, so a few repairs a second are usually small.
A lot coming into view at once can start a one-second stream of updates. At 30 Hz a guest can then count about 30
repairs during that second, even while standing still. The host shares the server's world and receives neither. In a
projected match, `resyncs` stays zero even if a repair fails and the server sends a replacement world. Check world
resends and whether the verified tick keeps advancing.

## What hiding costs on the network

Each machine runs the match itself, so what every player can see costs next to nothing to keep in sync, however many
objects move. What a guest's machine couldn't work out has to be sent:

| What | What a guest receives |
|---|---|
| An object that everyone sees moves, fights, dies | Nothing for the object itself |
| An object comes into view | The object, once |
| Something hidden changes something the guest sees | The changed object |
| A [command](commands.md#who-runs-a-command) a guest runs too | The command, as it was called |
| A command a guest doesn't run | What it changed, where the guest sees that |
| A player's [input](input.md) | The input, unless it works on something hidden (below) |
| Code that waits, on an object the guest sees | Nothing if the guest saw it start, or what it goes on with, once |
| An event sent to the whole match by an object the guest can't see | That tick's events |

Send an event to the object it is about rather than to the whole match. Only the players who see that object then
receive it. Keep the whole match for what everyone should hear, such as the end of a round. See
[events](events.md).

A guest isn't sent a player's input while something that player owns is hidden from the guest, and the code that reads
the input:

- runs on it
- changes it, or uses a hidden part of it
- changes who sees what

What the input moved is then corrected on that guest's machine, many times a second. Anything else a player owns can be
hidden at no such cost. So read the input on the objects everyone sees, and use a
[command](commands.md#who-runs-a-command) for what a player does to something hidden.

## Comparing hashes

Time travel hashes the world held on this machine at the shown tick. In a full-world match, compare the same
match and build after both peers have verified the chosen tick. Check that both actually show that tick.

With visibility, the server keeps private rules and each guest holds a projection. The network checks that
guest against the server's projection for that player. The host and guest can have different time travel
hashes even when everyone sees every object. Turning off hiding at runtime leaves the projection code in place.
Compare confirmed public results at the same tick and check each role's access separately. For a full-world
control, build both peers without visibility references.

## Testing a secret

Run the same match twice with the same public actions. For example, swap two private votes from
2 and 5 to 5 and 2. The public total stays 7. On an observer, record which fields are present,
their values and the HUD each frame from join through reveal. Compare the runs at the same game
steps. Check transient frames too. A predicted ballot with initial values can appear briefly.
Record its fields so you can tell whether they change with the private vote.

In a disposable build, deliberately show the observer one vote. The comparison should now fail
before reveal. This also checks that the test reads the field where a leak would occur.

## Good to know

- **The host sees everything.** A player who hosts runs the match on their machine, so it has every object (as does the
  editor's Play, playing alone). Test what is hidden with a second machine, and use a [dedicated server](network.md#dedicated-servers)
  where no player should hold the whole match. In a game where one side must not see the other (a seeker and
  hiders), the host shouldn't play on that side, or the match should run on a dedicated server, where no player is
  the host.
- **No host migration.** No player holds the whole world, so a game that hides state can't hand the match to another
  player when the host leaves ([When the host leaves](network.md#when-the-host-leaves)).
- **What a player can't see doesn't reach them any other way.** They don't receive the
  [commands](commands.md#who-runs-a-command) that use it, or the events and `View` lambdas of a hidden object.
