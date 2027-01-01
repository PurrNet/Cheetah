<!-- Written by the framework's docs tool from its shared page scripts.md: edit that page and write it again, not this file. -->

# Simulated scripts

A script is part of the match when it is a script that extends `SimulatedIdentity` (or one of the simulated bodies). Every machine runs the match's code the same way, on
the same ticks, with the same values: it is predicted, rolled back and checked every tick. Every other script (a HUD,
a camera, a sound) stays a plain script and runs on this machine alone.

```gdscript
class_name Enemy
extends SimulatedIdentity

@export var speed := 2.0                                 # the match's, set in the Inspector
var hp := 3                                              # the match's: the same on every machine
var leader: Enemy                                        # another simulated node
static var rage := 1.0                                   # the match's, one for the whole match
var _flash := 0.0                                        # this machine's


#@on(spawned)   # once it, and what was made with it, is made
func _on_spawned() -> void:
	if leader != null:
		speed = leader.speed


#@simulate   # every tick, on every machine
func _move(delta: float) -> void:
	position += -basis.z * speed * rage * delta


func _process(delta: float) -> void:                     # Godot's, every frame, this machine
	_flash = maxf(0.0, _flash - delta)
```

## Which class to extend

| Extend | In place of | For |
|---|---|---|
| `SimulatedIdentity` | `Node3D` | Anything in 3D without physics |
| `SimulatedIdentity2D` | `Node2D` | Anything in 2D without physics, and 2D managers |
| `SimulatedRigidBody3D`, `SimulatedRigidBody2D` | `RigidBody3D`, `RigidBody2D` | A body that falls and collides |
| `SimulatedCharacterBody3D`, `SimulatedCharacterBody2D` | `CharacterBody3D`, `CharacterBody2D` | A character moved by its velocity and the slide (see [Physics](physics.md)) |
| `SimulatedAnimatableBody3D`, `SimulatedAnimatableBody2D` | `AnimatableBody3D`, `AnimatableBody2D` | A moving platform or door |
| `SimulatedVehicleBody3D` | `VehicleBody3D` | A car on wheels (see [Cars](cars.md)) |
| `SimulatedArea3D`, `SimulatedArea2D` | `Area3D`, `Area2D` | A zone that notices who enters and leaves |
| `SimulatedComponent` | `Node` | A child that adds data to the simulated node above it |

Walls and floors need no script: plain `StaticBody3D`, `StaticBody2D` and `TileMapLayer` nodes of your main scene are
in the match by themselves. A game is 3D or 2D: its simulated bodies are all of one kind.

Extend the class of the node the script is on. `SimulatedIdentity` on a `RigidBody3D` has no place of its own to move,
because the body has it: the build says so, and which class to extend.

Two more have no node of their own: `SimulatedSystem` (in place of `RefCounted`), code over many nodes (below), and `SimulatedEvents`, an autoload of signals the whole match hears
(see [Events](events.md)).

## The match's and this machine's

- **The match's fields** are sent, rolled back and checked every tick, and are the same on every machine. Only the
  match's code changes them.
- **Statics** of a script that extends `SimulatedIdentity` (or one of the simulated bodies) are the match's too: one value for the whole match, which starts again at its
  first value when a match starts.
- **A field whose name starts with `_`** is this machine's: never sent, rolled back or checked. This machine's code reads and writes it.
- **This machine's code reads the match.** A plain script, the page or a `_process` reads a simulated object's
  fields as this frame shows them, and changes nothing of the match: to change it, send a [command](commands.md). A
  floating-point field is read blended between the last tick and this one, as a moving object is shown gliding, so a
  timer going from 0.1 back to 60 reads the values between for a frame. What must show exactly goes in an integer
  field (whole seconds left), which isn't blended.

- **A leading underscore says which is which**: `var _flash`, `static var _cache` and `@onready var _visual` are this
  machine's; every other field, typed, is the match's.
  A constant, a signal or a class inside the script can have one too: `const _SPARKS := preload("res://sparks.tscn")`,
  `signal _lid_moved`, `class _Popup extends Label:`.
- **A node dragged into a field in the Inspector** (`@export var goal: Goal`, `@export var doors: Array[Door]`) is the
  match's too. The node needs no script: a `Marker3D`, a `Node3D` or an `Area3D` comes into the match because the field is
  set to it, for its place (`@export var muzzle: Marker3D`, then `muzzle.global_position`). It goes with the simulated node
  or body it's under, and one that code moves is shown there. For a camera, a label or anything else this machine shows,
  start the field's name with `_`. Simulated code that names a field starting with `_` is refused (PGD0074). A node can be
  named by its path too, `@onready var door: Door = $"../Door"` ([A node by its path](spawning.md#a-node-by-its-path)).
- **One on a bone goes with the animation** where the match plays it, by a `PurrAnimator`
  ([Where a bone is](animator.md#where-a-bone-is)). What any other `AnimationPlayer` moves can't be such a node, and the
  build says so (PGD0106).
- **Simulated functions** are the ones with `#@simulate`, `#@on(...)` or `#@command` above them, and the helpers they
  call. A helper's name doesn't start with `_`.

### Wiring a node in a text scene

Dragging a node into an exported node field in the Inspector writes two things to `.tscn`.
If you write the scene by hand, list the field name in the referring node's header as well as
setting its path. For example, a bell with a field named `tower` can refer to its sibling `Tower`.

```
[node name="Bell" type="Node3D" parent="." node_paths=PackedStringArray("tower")]
script = ExtResource("1")
tower = NodePath("../Tower")
```

Use the field's exact spelling in both places. If the exported property is `Tower`, capitalize
both occurrences of `tower`. Without the header entry, Godot can leave the field null even when
the target exists. A field that stores a `NodePath` value itself needs only the path.

## What every simulated node has

The simulated classes give your script these, so your own fields and functions need other names (Godot refuses a
second `alive`, say):

| Name | What it is |
|---|---|
| `owner_id` | The player who owns the node, or 0 for nobody ([Owners](spawning.md#owners)) |
| `is_owner` | Whether this machine's player owns it. For plain code and views |
| `alive` | For plain code and views. A destroyed node is hidden first because a correction can bring it back. In simulated code, `is_instance_valid(target)`, `target != null` and `if target:` say whether the node is still in the match |
| `entity` | Which of the match's entities the node shows. Empty until the match makes it |
| `give_ownership(player)`, `remove_ownership()` | Change the owner, in simulated code |
| `early_spawned`, `spawned`, `destroyed` | Signals: the node is made (before its first tick), is in the match, is gone |
| `shown`, `hidden` | Signals: this machine starts or stops showing it ([Hiding state from players](visibility.md)) |
| `joint_broke` | A signal of `SimulatedRigidBody3D`, `SimulatedAnimatableBody3D` and `SimulatedVehicleBody3D`: a joint on it broke ([Physics](physics.md#joints)) |

A `SimulatedComponent` has `owner_id`, `is_owner`, `alive` and `entity` too. As any node of Godot, it has the node it's on
as its `get_parent()`, and `queue_free()` in it frees the component alone: that node stays.

## Every tick

A function with `#@simulate` above it runs every tick, on every machine, for every object of its class. Name it as you like. Within a
class, methods run in the order they're written; say otherwise where it matters:

```gdscript
class_name Wolf
extends SimulatedIdentity

var hunger := 0.0


#@simulate
func _move(delta: float) -> void:
	hunger += delta


#@simulate @after(_move)   # after another function of this script
func _bite(_delta: float) -> void:
	pass


#@simulate @after(Enemy)   # after Enemy's
func _chase(_delta: float) -> void:
	pass


#@simulate @before(Stages.TICK)   # before every other tick function
func _prep(_delta: float) -> void:
	pass


#@simulate @after(Stages.TICK)   # after every other tick function
func _clamp(_delta: float) -> void:
	pass


#@simulate @after(Stages.PHYSICS)   # after the physics step
func _land(_delta: float) -> void:
	pass


#@simulate @after(Stages.ANIMATION)   # after the animator step, before the physics
func _aim(_delta: float) -> void:
	pass
```

A tick that changes a body or queries physics runs before the physics step. A tick that sets its animator runs
before the animator step. One that only reads its animator, or [where a bone is](animator.md#where-a-bone-is), runs after
it. One that [moves a bone](animator.md#move-a-bone) runs after it too, and before the physics step.
Ordering ticks against each other
keeps those defaults unless the order puts a tick on the other side of a step. One set to
run after every other tick runs after those that follow the physics step too. If it changes a body, it still
runs before that step, and skips the ticks after it.

The match's clock (its tick, the tick's length, pausing) is on `Match`: see
[The match clock, pausing and slow motion](time-scale.md).

### Attributes

`#@simulate` is one of Cheetah's **attributes**: comments that start with `#@`, on the lines right above what they are for.
Several go on one line, with an `@` before each, or on lines of their own, and a comment of yours can follow them. The
script editor offers them as you type `#@`, and a misspelled one is an error as you save. A tick function takes the
tick's length, `delta`.

| Above a function | It runs |
|---|---|
| `#@simulate` | Every tick |
| `#@on(damaged)` | In the match, as a signal is emitted ([Events](events.md)) |
| `#@on(damaged) @local` | On this machine, as the signal is emitted. With `@verified` too, once the server confirmed it |
| `#@on_changed(hp)` | As a field changes, with `@local` and `@verified` as above ([Views](views.md#reacting-when-a-field-changes)) |
| `#@command @with_ownership`, `#@command @sender` | As a player's machine sends it: the owner's alone, or anyone's ([Commands](commands.md)) |
| `#@view_call` | On this machine, where simulated code calls it ([Views](views.md)) |

`@after(...)` and `@before(...)` order what the match runs. Above a field go `#@position` and `#@rotation`
([Smoothing](views.md)), `#@match_result` ([The result](match-result.md)) and those of an [input](input.md).

Write every simulated script with attributes. They replace the calls that scripts made in `_ready`, like
`Simulated.on(tick, _move)`. Those calls are obsolete: they still work, and each is a warning with the attribute to write
instead. **Project > Tools > Cheetah: Update Scripts** changes them all ([From 0.56 and older](upgrade.md#from-056-and-older)).

Two things are still calls in `_ready`:

- **What a plain script hears**, as a HUD or a camera has no attributes: `Simulated.local(target.hit, _flash)`
  ([Events](events.md#on-this-machine)). So is its console command ([Run a command on this machine](dev.md#run-a-command-on-this-machine)).
- **A function of the script it extends**, run for this class alone: `Simulated.on(damaged, _flinch)`.

## When it is made, and destroyed

Two events start an object. The first comes as it is made; the second once everything made with it (the scene's
objects, a prefab's parts) has had its first, so another object it names is ready. Then the object ticks until it is
destroyed.

| Moment | Mark |
|---|---|
| As it is made | `#@on(early_spawned)` |
| Everything made with it is ready | `#@on(spawned)` |
| Destroyed | `#@on(destroyed)` |

Use `early_spawned` to initialize the node's own fields. Read exported links to other scene nodes
in `spawned`, after the scene has wired them. For example, a puzzle can compute its grid position in
`early_spawned` and count the mirrors in an exported array in `spawned`.

Godot's `_ready`, `_process` and `_physics_process` stay Godot's: this machine's code, which reads the match and changes
nothing of it. A function runs in the match only with a mark above it: a `_tick` or `_on_<signal>` with none is refused
(PGD0097).

## Methods with no mark

A method with no mark is a helper: it runs where it's called. What it does says who may call it:

| The helper | Who may call it |
|---|---|
| changes nothing and shows nothing: maths, a question about the match | both the match's code and this machine's |
| changes the match | the match's code |
| uses what only this machine has: the engine's objects, a label, a sound | this machine's code. It may read the match |

A helper that nothing calls yet is fine, whichever it is. It can call another object's methods through a reference (see
[Spawning](spawning.md)).

An error is where the two sides meet: at the call that crosses, or at the line that shows something in a helper that also
changes the match.

```gdscript
func refill() -> void:
	gold = 100              # changes the match

func flash() -> void:
	_label.show()           # uses what only this machine has

#@simulate
func _step(_delta: float) -> void:
	refill()
	flash()                 # PGD0021: write Simulated.view(func(): flash())

func _process(_delta: float) -> void:
	refill()                # PGD0099: send a command

func _exit_tree() -> void:
	coins.clear()           # PGD0099

func buy() -> void:
	gold -= 5
	_label.show()           # buy does both: write Simulated.view(func(): _label.show())
```

To change the match from this machine's code, send a [command](commands.md). What an object
does as it goes belongs in the method that hears it destroyed ([When it is made, and destroyed](#when-it-is-made-and-destroyed)).

With `#@simulate` above it, `_move` runs in the match. Inside it, call
`advance(direction, delta)` as in [Your first game](getting-started.md). An `_advance` with no mark
is local: a leading `_` marks a function as this machine's, whatever it does. For PGD0021, rename both the
helper and its calls if it does simulation work. For display work, call it in a view: `Simulated.view(func(): _flash())`.

### Constants and grid cells

A simulation `const` holds one `int`, `float`, `bool`, `String`, `Vector2`, `Vector3`, `Vector4`,
`Vector2i`, `Vector3i`, `Quaternion` or `Color`, an array of one of those (`const STEPS: Array[int] = [3, 5, 8]`), or a dictionary
(`const COSTS: Dictionary[int, int] = {1: 50, 2: 75}`). An array of text and a dictionary go in a simulated node's or
component's script, not in a system's or an input's. Changing a constant gives PGD0031: change a copy
(`COSTS.duplicate()`), or make it a typed field. For a grid, keep the cell size constant and fill the field when the board spawns.

```gdscript
class_name Board
extends SimulatedIdentity2D

const CELL_SIZE := 32
var cells: Array[Vector2i] = []

#@on(spawned)
func _fill() -> void:
	cells.append(Vector2i(0, 0))
	cells.append(Vector2i(1, 0))
```

The field is mutable match state.

## The types a field may have

- `int`, `float`, `bool`, `String`, vectors (`Vector2`, `Vector3`, `Vector2i`, `Vector3i`), `Quaternion`, `Color`,
  `Rect2`, `Rect2i`, `AABB`, and their usual methods. `AABB.intersects_ray` and `intersects_segment` are refused
  (`PGD0022`): cast a [ray](physics.md) instead.
- Enums: `enum ZoneKind { SAFE, REPAIR = 2, HAZARD }`, as field types, dictionary keys and `match` arms.
  Use `ZoneKind` for a helper that takes or returns a zone. Where the signature says `int`, pass or return
  `int(ZoneKind.REPAIR)` to use its number.
- Other simulated nodes, `SimulatedIdentity` for one of any script.
- A `Resource` class of yours (see [Read-only data assets](scriptable-objects.md)).
- Data classes: a `class Slot:` written in a simulated script (see [Collections](collections.md)), with its functions
  (see [Logic that several scripts share](modules.md)).
- Typed arrays (`Array[Player]`), `Packed*Array`s and typed dictionaries (`Dictionary[String, int]`) of those (see
  [Collections](collections.md)). An untyped `Array` or `Dictionary` is refused (PGD0005, PGD0008).
- A player's number. A variable that holds a player has one number for nobody: 0, or a number below it that your scripts
  give it, as in `var seeker := -1`. Your scripts read that number in the match and in a view. A script that uses
  another one for the same variable, such as `seeker == 0`, is refused with what to write (PGD0135). `owner_id` is 0 for
  nobody.

An `int` and a `float` of the match have 32 bits, where Godot's have 64:

| You write | Godot | The match |
|---|---|---|
| `big * big` of 100000, `t += t` of 2000000000 | `10000000000`, `4000000000` | goes round to the other end past 2147483647: `1410065408`, `-294967296` |
| `3000000000`, `0xFFFFFFFF`, `1 << 40` | the number | refused (PGD0103): keep a big count in a `float`, or in smaller units |
| `9999999.0 + 0.6`, `float(16777217)` | exact | `10000000`, `16777216`: a `float` keeps about 7 digits |
| `INF` | past every number, and prints as `inf` | the largest `float`, `3.4028235e38`: `var far := INF`, `far == INF` |
| `a / b` and `a % b` of `int`s where `b` is 0 as it runs | an error, and the function stops | `0` |

A `Vector2`'s and a `Vector3`'s parts have 32 bits in Godot too.

Math is the match's own, bit for bit the same on every machine. Random numbers are the match's too: see
[Random numbers](random.md).

A simulated class can extend another (see [Inheritance](inheritance.md)), and the match's code can wait, in the
match's time, which stops while the match is paused (see [Coroutines](coroutines.md)).

- **Moving and turning**: `translate`, `rotate_y`, `look_at` and the others work as in Godot, with `Quaternion` math.
- **Waiting**: `await get_tree().create_timer(0.4).timeout`, `await get_tree().physics_frame`, or a function of yours
  that waits.

## Code over many objects

A static function with `#@simulate` above it that takes several simulated classes runs once for each object that has them all. Use it in
place of looking up another script of the same object.

Here a `SimulatedComponent` child (`Stunnable`) adds data to the node above it, and a `SimulatedSystem`, which holds no
state of its own, runs over every node that has the parts its function asks for.

```gdscript
class_name StunSystem
extends SimulatedSystem


#@simulate @before(Stages.PHYSICS)
static func recover(guard: Guard, stunnable: Stunnable, delta: float) -> void:   # each node with both
	stunnable.seconds_left = maxf(0.0, stunnable.seconds_left - delta)
```

## Data with no object

### Reading a batch in a view

One view can draw every bullet. Ask for the component each frame to get the same blended values a view would
see. Copy a field into your own buffer for an instanced mesh, or read the batch once to build your own instance
data. Rows can move when entities spawn or disappear. Use the returned count for this frame.

Use the component and field names from the game. The extension packs the field in native code and replaces the
contents of your packed array. For custom packing, `read` hands the callback a packed byte copy of the rows and
the distance in bytes between them. `Simulated.find_all(Enemy)` still finds nodes.

```gdscript
var positions := PackedVector3Array()

func _process(_delta: float) -> void:
    var bullets := Purr.find_all("Bullet")
    var count := bullets.copy_to(positions, "position")
    # Upload positions for count instances.
    bullets.read(func(bytes: PackedByteArray, stride: int) -> void:
        # A Vector3 at offset 0, for a Bullet whose first field is position.
        for i in count:
            var x := bytes.decode_float(i * stride)
            # Use x in your own layout.
    )
```

A line the match can't run is refused before Play, at its line, with what to write instead.
