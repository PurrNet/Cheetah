<!-- Written by the framework's docs tool from its shared page spawning.md: edit that page and write it again, not this file. -->

# Spawning, owners and finding objects

The match's code makes and destroys the match's objects, the same on every machine. What it makes is in the match
from the end of the tick: every machine shows it from then on.

## An object for each player

When the host plays too, the match handles that player's join at the end of the first tick.
If a scene object increments `age` from zero every tick, its join handler already sees `1`.
A check for `age == 0` would skip the first player. For setup that should happen only once,
store a flag in the match and set it when you create the objects. A checkpoint keeps the flag
alongside those objects.

In Unity, the **Player Spawner** component does this without code: give it a player prefab and, if you like, spawn
points. In Godot, add a **PurrPlayerSpawner3D** node (**PurrPlayerSpawner2D** in a 2D game) to the main scene and drag
the player's `.tscn` into its **Player Scene**. Its **Spawn Points** can be `Marker3D` nodes. In Unreal, drag a **Purr
Player Spawner** into the level from **Place Actors > PurrNet Cheetah**. To do more than that, write your own.

Hear each player join, make their object, and give it to them. A player who comes back, or who joins a match loaded
from a checkpoint, may still have theirs ([A player who comes back](events.md#a-player-who-comes-back)), so look for it
first:

```gdscript
class_name Arena
extends SimulatedIdentity

@export var player_scene: PackedScene
var joined := 0


#@on(Simulated.player_joined)
func _on_player_joined(player: int) -> void:
	for body: Player in Simulated.find_all(Player):
		if body.owner_id == player:
			return                                       # they still have theirs

	var p := player_scene.instantiate() as Player        # 1. give it its type
	p.position = Vector3(joined * 4.0, 1.0, 0.0)         # 2. set it up: its place, its fields, its owner
	p.number = joined
	p.give_ownership(player)
	add_child(p)                                         # 3. add it
	joined += 1
```

The build bakes the scene's nodes, colliders and Inspector values. Set the new node's initial values
between instantiating it and adding it. They override the Inspector values.
The root keeps the position and rotation saved in the packed scene. Setting only its position keeps
its rotation, and setting only its rotation keeps its position. When you add a simulated child to a
simulated parent and neither is a physics body, both values are local to that parent.
For example, a 2D stamp saved at (36, 22) with a rotation of 0.75 radians keeps that rotation
when you override only its position. If you override only the rotation, its local offset stays (36, 22).

A scene with nothing to set is added in one line: `add_child(crate_scene.instantiate() as Crate)`.

The scene is an `@export var crate_scene: PackedScene` set in the Inspector, or named by its path: `preload("res://crate.tscn")`.
The path can also be worked out as the game runs, so items can be made by their ids with no list of scenes to keep:

```gdscript
func give(id: String) -> void:
	var scene: PackedScene = load("res://items/%s.tscn" % id)
	if scene == null:
		return   # no such item
	add_child(scene.instantiate() as Item)
```

The build finds the project's scenes for this: every one whose root is an `Item`, or a class that extends it. Each is loaded
the first time a match makes it. `Simulated.scenes(Item)` lists them all, in their paths' order, on every machine the same:

```gdscript
func give_any() -> void:
	var scene: PackedScene = Simulated.scenes(Item).pick_random()
	add_child(scene.instantiate() as Item)
```

A view can call it too, for a shop's list of items, where simulated code asks for scenes in one of these two ways.

The path is the scene's `res://` path; for any other, `load` gives null and the log names it.
An export must have these scenes: with a preset that exports only some, the export fails with an error that names those it leaves out.

For the rest of its run, the code that made a node can use it as any other: its fields, its functions, its place, its body
(`p.linear_velocity = Vector3.UP`) and the nodes in its exported fields (`p.gun.ammo = 3`). All of that is part of the spawn.
Its own `#@on(early_spawned)` runs at the end of the tick, after those lines.

Where it goes is the line that adds it, as in Godot:

| Line | The new node's parent | Its `position` is from |
|---|---|---|
| `add_child(p)` | This node | This node |
| `add_sibling(p)` | This node's parent | The parent |
| `course.add_child(p)`, `course` another simulated node | `course` | `course` |
| `owner.add_child(p)` | The root of the scene this node was placed in | That root |
| `owner.add_sibling(p)` | That root's parent | The parent |
| `get_tree().current_scene.add_child(p)` | None: the top of the match's scene | The world |
| `get_tree().root.add_child(p)` | None, and it [stays when the scene changes](scene-loads.md#keeping-an-object-across-loads) | The world |

Where the owner is the root of the match's own scene, `owner.add_sibling(p)` puts `p` beside it, as `get_tree().root.add_child(p)` does,
and `p` stays when the scene changes.

The deferred forms mean the same, as the match adds nodes at the end of the tick either way: `add_child.call_deferred(p)`,
`call_deferred("add_child", p)`, `Callable(self, "add_child").call_deferred(p)`, `(func(): add_child(p)).call_deferred()`. A node
that has no owner in the match, such as the root of a scene that code instantiates or a node of a scene whose root isn't simulated,
has `owner.add_child(p)` and `owner.add_sibling(p)` put `p` at the top of the scene.

A node spawned under another moves with it. Under a physics body it doesn't: a body moves in the world, so the new node
stays at the top of the scene, where its `position` put it. Inside a scene, what's under a plain `Node` goes along too,
which it doesn't in Godot: the build warns of it (PGD0092), and a `Node3D` or `Node2D` in its place does the same in both.

## Removing it when they leave

In the player's own script, every player object hears that a player left; the one they owned destroys itself:

```gdscript
class_name Player
extends SimulatedIdentity

var number := 0


#@on(Simulated.player_left)
func _on_player_left(player: int) -> void:
	if owner_id == player:
		for board: Scoreboard in Simulated.find_all(Scoreboard):
			board.record_exit()
		queue_free()
```

`queue_free()` destroys it at the end of the tick, on every machine. Another object is destroyed the same way through a
reference to it, as an entity you hold is. This machine's code (a HUD, a `_process`) doesn't destroy what the
match has: it sends a [command](commands.md) that does. For an explosion or a sound as it goes, hear its destroyed
event in a function with `#@on(<signal>) @local` above it ([Events](events.md)).

The build refuses it at its line (PGD0099): `queue_free()` in `_process`, in a `Simulated.view` or in a button's function.
A node your code made for itself, like a ghost that shows where a wall would go, is its own to free.

What this machine's code destroys all the same is made again in the next frame, as the match still has it: the last one
is gone with what your code had put on it.

Put one `Scoreboard` in the main scene alongside `Arena` to count departures. The player updates it
before leaving. Keeping that counter separate lets `Arena` spawn a `Player` without `Player` having
to look up `Arena` in return. That cycle can [crash Godot 4.7.2 at exit](testing.md).

```gdscript
class_name Scoreboard
extends SimulatedIdentity

var departures := 0


func record_exit() -> void:
	departures += 1
```

`other.queue_free()` destroys another simulated node. In a `SimulatedComponent`, `queue_free()` frees the component alone,
and the node it's on stays. A `player_joined` or `player_left` handler runs once for each node
of its script, and changes that node's own state, as `queue_free()` here ([Events](events.md#to-the-whole-match)).

## Owners

Every simulated object can have an owner, one of the match's players. Input read in an object's tick is its owner's
(see [Input](input.md)); an object with no owner reads the host's. Its owner is also who may send its owner-only
commands ([Commands](commands.md)).

A player is the same player on every machine: the one a join or a leave names, an object's owner, a command's sender.
The match's code keeps one in a field and compares two; it doesn't count with one or make one, since what the network
calls a player is this machine's. This machine's code may read a player's number, to show "Player 2" or pick a color.
Whether this machine's player owns an object, `is_owner`, is this machine's answer: read it in a `_process` and
plain code, and compare the owner with a player in the match's code.

```gdscript
class_name Round
extends SimulatedIdentity

var seeker: int                                          # the player who seeks
var has_seeker := false


#@on(Simulated.player_joined)
func _on_player_joined(player: int) -> void:
	if not has_seeker:
		seeker = player
		has_seeker = true
```

- `owner_id` is the player who owns it, the same on every machine. `is_owner` says whether this machine's player does:
  it is for views and `_process`.
- In the match's code, compare players (`owner_id`, a field that holds one) with `==` and `!=`. A player isn't a number
  to count with: for a seat or a color, keep a field of your own, `var slot: int`.
- Plain scripts read `owner_id` and fields holding a player as integers starting at 1. **0 means nobody.**
  For example, assigning the player from `player_joined` to `second` makes it a player field even if you
  declared it as an `int`. Initialize it with `var second := 0` and wait for `board.second != 0` in a test.
  A negative value such as `-1` also means nobody in the simulation and reads back as 0, so
  `board.second != -1` can pass before the guest arrives.
- After `give_ownership(player)`, `owner_id` reads the new owner at once in the code that gave it, and in the rest of
  the match from the end of the tick. After `remove_ownership()` it reads the previous owner until the tick ends. To
  give a player both an explorer and a compass that isn't its child, call `explorer.give_ownership(player)` and
  `compass.give_ownership(player)` with the same argument.

### Its children get the owner too

An owner given to an object is given to the simulated objects under it as well, at any depth: a player's hands, their
weapon, the turret on their tank. It's the same whether you give it as you spawn the object or later. So a child's own
simulated code reads that player's input too, with nothing to write.

- Giving the parent another owner gives it to every child, also to one you had given to somebody else. To have one
  child differ, give it its own owner after the parent's.
- Taking the parent's owner away takes it from the children of that same player. A child of another player keeps theirs.
- What you put under an owned object **later** keeps the owner it has, or none, also when you spawn it there. Give it
  one when you do, as when a player picks up a weapon.
- A child gets an owner if it has simulated code of its own. One that is only a model or a collider needs none.

To give each child its own owner instead, turn off **Project Settings > Cheetah > Propagate Ownership**
([A game's settings](settings.md)).

### A player's own object

To get the node that stands for a player, look through its class for the one whose `owner_id` is that player:

```gdscript
class_name WalletPlayer
extends SimulatedIdentity

var coins := 100
```

The shop then takes the buyer's coins:

```gdscript
class_name Shop
extends SimulatedIdentity

var sold := 0


#@command @sender
func buy(sender: int, price: int) -> void:
	for buyer: WalletPlayer in Simulated.find_all(WalletPlayer):
		if buyer.owner_id != sender:
			continue
		if buyer.coins >= price:
			buyer.coins -= price
			sold += 1
		return
```

A player takes or hands back an object by sending a command: see [Commands](commands.md).

## Finding objects, and other objects' fields

`Simulated.find_all(T)` gives every object of a class. A field of a simulated class's type names another object: read its
fields and call its methods through it, and test it first, as it may name nothing.

```gdscript
class_name Turret
extends SimulatedIdentity

var reach := 8.0


#@simulate
func _shoot(_delta: float) -> void:
	var target: Target = null
	var best := reach
	for t: Target in Simulated.find_all(Target):
		var away := t.position.distance_to(position)
		if away >= best:
			continue
		best = away
		target = t
	if target != null:
		target.hurt(1)                                   # another node's function
```

This machine's code finds them too, to show them:

`Simulated.find_all(Target)` in a HUD's `_process`.

The order can differ from the scene tree. To fill the lowest free seat, compare a seat number on each
free object instead of taking the first one you find.

Walk it with a typed `for` (`for t: Target in Simulated.find_all(Target):`), in the match's code and in `_process`.
`size()` counts them and `is_empty()` says there are none. To keep some of them, put them in a typed array
(`var winners: Array[Target] = []`) inside the loop.

### A node by its path

Simulated code finds a node of its own scene as any script does, with `$Door`, `%Door` or `get_node("../Door")`. The node needs
no script: a `Marker3D` comes into the match for its place.

```gdscript
class_name Lever
extends SimulatedIdentity

@onready var door: Door = $"../Door"
@onready var handle: Marker3D = %Handle


#@simulate
func _pull(_delta: float) -> void:
	door.open = position.distance_to(handle.global_position) < 1.0
```

A node that code made isn't in the opened scene, so `$"../Door"` finds nothing from it. Start from the scene's root, with
`get_tree().current_scene`:

```gdscript
class_name Visitor   # code makes it
extends SimulatedIdentity

var door: Door


#@on(spawned)
func _came() -> void:
	door = get_tree().current_scene.get_node("Door") as Door
```

- **Write the path there.** The build finds the node, so a path worked out as the game runs is an error. To choose one of several,
  hold them in a field: `@onready var doors: Array[Door] = [$Door1, $Door2]`.
- **A path that names nothing is an error of the build.** Where only some scenes have the node, use `get_node_or_null` and test it.
- **A path starts from the script's own node or from the scene's root**, not from another node (`other.get_node("Door")`).
- A `Label` or another node with no place isn't in the match. Use it in `_process` or `Simulated.view(func(): ...)`.

A reference to an object that is gone, or that was never set, names nothing. A read through it gives zeros, a change
through it does nothing and the match goes on. While you develop, the line logs an error once that names the reference.
Test it first, and it says nothing:

```gdscript
if not is_instance_valid(target): return
target.hurt(1)
```

An object spawned in this tick passes that test in the code that spawned it. For other objects' code it's null until the
tick ends, as its values can't be read before.

## Changing the parent

An object can be put under another, and taken out again. The parent changes at the end of the tick. Where the code has
just made one of the two, that code finds the one under the other at once.

```gdscript
class_name Rider
extends SimulatedIdentity

@export var seat: Seat


#@on(spawned)
func _mount() -> void:
	if seat == null:
		return
	reparent(seat, false)                                # false: keep its place under the new parent
	position = Vector3.UP
```

Without `false`, it keeps its place in the world instead; set its place under the parent only with `false`, as the
other is worked out when the tick ends. Taking it out again is the same call with no parent (`null`).

`reparent(null)` takes it out from under the simulated node it is under: it goes to the top of the scene, or back under
the plain node it started under. `get_parent()`, `get_child_count()` and `get_child(i)` read the result.
Physics bodies can't be reparented.

## Teleporting

An object glides between ticks on screen. After moving one far away, call `Simulated.snap(self)`, and it appears there instead of
sliding across the level:

```gdscript
class_name Crate
extends SimulatedIdentity

var home := Vector3.ZERO


#@simulate
func _fall(_delta: float) -> void:
	if position.y > -10.0:
		return
	position = home
	Simulated.snap(self)
```

Call it in the same tick as the move: a respawn, a portal, wrapping round the screen's edge. Another object is snapped
through a reference to it.

`Simulated.snap(other)`, `other` another simulated node or a field that names one.
