<!-- Written by the framework's docs tool from its shared page views.md: edit that page and write it again, not this file. -->

# What only this machine shows

Your simulated code is the match: it runs the same on every machine, rolled back and checked. What a machine shows
(an animation, a sound, a UI panel, particles) is that machine's, and you write it apart from the match. A
script that extends `SimulatedIdentity` (or one of the simulated bodies) holds both: the match's fields and code, and beside them what this machine shows of it.

```gdscript
class_name Knight
extends SimulatedIdentity

signal damaged(amount: int)

var hp := 10


#@on(damaged)   # the match
func _hurt(amount: int) -> void:                       # the match
	hp -= amount
	Simulated.view(func(): (get_node("AnimationPlayer") as AnimationPlayer).play("hit"))   # once the tick has run here
	if hp <= 0:
		Simulated.view_verified(func(): (get_node("DeathScreen") as Control).show())       # ...once the server confirmed it


#@on(damaged) @local   # this machine, when it hears the event
func _show_hurt(_amount: int) -> void:                 # this machine, when it hears the event
	(get_node("HitSound") as AudioStreamPlayer3D).play()


func _process(_delta: float) -> void:                  # every frame
	(get_node("GameOver") as Control).visible = hp <= 0
```

- **A function with `#@on(<signal>) @local` above it** hears an event of the match on this machine, as this machine predicted the tick: a rollback
  may take it back, so let it start an effect, not count. A function with `#@on(<signal>) @local @verified` above it hears it once the server confirmed
  the tick. Network rollback can't take that confirmation back. Playing a [recording](testing.md)
  can deliver the event again.
- **A `_process`** runs on this machine every frame, reading the match's fields as this frame has them: a health
  bar, a panel shown while something is true, a model's wobble.
- **A field whose name starts with `_`** is this machine's: never sent, rolled back or checked. Only this machine's code reads and
  writes it.
- **`Simulated.view(func(): ...)`**, where the cause is: each machine runs the lambda once, after the tick has run
  there, as it predicts it; **`Simulated.view_verified(func(): ...)`** runs it once the server has confirmed the tick.
  What the lambda reads of the match is copied at its line, and it changes nothing of the match.
- Godot's events are signals, and the line above a function says which one runs it: `#@on(damaged)` in the match,
  `#@on(damaged) @local` on this machine as it predicts the tick, and `#@on(damaged) @local @verified` once the server
  confirmed it.

## Show or hide an object

Keep a field of the match that says which object is seen, and set both from it in a `_process`:

```gdscript
class_name Racket
extends SimulatedIdentity

var raised := false                      # the match's


#@command @with_ownership
func lift(up: bool) -> void:
	raised = up


func _process(_delta: float) -> void:    # this machine, every frame
	(get_node("RacketUp") as Node3D).visible = raised
	(get_node("RacketDown") as Node3D).visible = not raised
```

Every frame shows the field as it is now: from this machine's first frame, for a player who joins later, and after a
prediction the server didn't agree with. Code that runs once, when the field changes, misses all three. Keep that for what
plays once, such as a sound.

This only shows and hides. When another object has to feel it (a collider that should stop touching, simulated code that
should stop), it's the match's to change, in your simulated code.

## Motion between ticks is drawn for you

The match runs a fixed number of ticks a second, and the screen draws more frames than that. Each frame, what you read of
the match is already blended between its last two ticks, so you never write that smoothing yourself:

| Where the value is | What a frame sees |
|---|---|
| A simulated object's position, rotation and scale | Blended. After a wrong prediction, position and rotation also ease to the right place |
| A field with a decimal number, a vector of them, a rotation or a color | Blended |
| Such a field inside a struct that is itself a field | Blended |
| A whole number or a vector of them, a bool, an enum or text | The latest tick's value |
| **Anything in a list, an array, a map or a set**, decimal numbers and vectors too | The latest tick's value |

**So a whole number or a bool changes before the object gets there.** On the frame where `grounded` turns true, the character
is still drawn a little above the floor, up to a tick behind. A landing effect placed at the object's position, or a test that
reads both, sees them disagree. Compare the two in simulated code, where they are of the same tick, and keep the answer
in a field.

**What another player spawns is drawn from where it began.** Their input reaches your machine a moment late, so a ball they
kicked has already flown some way when you first hear of it. It still appears where they kicked it, then catches up with
where the match has it, 180 ms at most. It takes the straight way there, so a ball that bounced meanwhile cuts that corner.
To show one where it already is instead, [snap it](spawning.md#teleporting) as it spawns, in the match's early spawned event.

A collection isn't blended because its items come and go: item 3 may be another thing than item 3 of the tick before.
Something that moves and is kept in one is therefore drawn in steps, 30 times a second at 30 ticks.

**Make each thing that moves a simulated object of its own.** Thrown crates are the usual case. Instead of one list with
every crate's position, spawn a crate for each:

```gdscript
class_name ThrownCrate
extends SimulatedIdentity

var velocity := Vector3.ZERO


#@simulate
func _fly(delta: float) -> void:
	velocity += Vector3.DOWN * 9.81 * delta
	position += velocity * delta                             # every frame draws it between two ticks
```

[Spawn](spawning.md) one when it's thrown, and visit them all with `Simulated.find_all(T)`. A crate that lies still costs little to
keep. A body of the match's [physics](physics.md) is blended the same way.

- **Keep a position in decimal numbers.** One kept as whole millimeters or whole degrees is shown in steps. The match
  gives every machine the same decimal results, so there's no need to round for that.
- **Keep an angle as a rotation**, or [mark the field](#smooth-corrections-on-a-model-you-place-yourself). A plain number
  going from 359 to 1 is blended through 180.
- **A jump on purpose**, like a teleport or a round starting over, is blended too. `Simulated.snap(self)` shows the new place at once.
- **Collections stay right for what doesn't move**: scores, an inventory, which walls are broken.

## Smooth corrections on a model you place yourself

The simulation already smooths prediction errors on the position and rotation of simulated transforms and physics
bodies. If the engine places the model for you, there's nothing to add. Scale gets ordinary interpolation between ticks.

For a model you place yourself, mark the **match fields** that hold its position and rotation. Suppose your
simulation tracks the tip of a crane. Here's how to place a visual child called Hook at that tip every frame.

```gdscript
class_name Crane
extends SimulatedIdentity

#@position
var tip := Vector3.ZERO
#@rotation
var turn := Quaternion.IDENTITY


func _process(_delta: float) -> void:
	var hook: Node3D = $Hook
	hook.position = tip
	hook.quaternion = turn
```

Use a floating-point number or vector for position, and a quaternion or an angle in radians for rotation.
Rotations take the shorter arc. A field's name alone has no effect.

When a prediction is wrong, the match corrects immediately. The next frame keeps the hook where you saw it
and eases out the difference. How long that takes follows the connection: half the error is gone in about 0.7 of the time
your machine runs ahead of the server, so some 25 ms at a ping of 10, and never more than 75 ms. The rest goes at a steady speed, so the hook is where the match has
it after about 2.4 times that, 180 ms at most, unless another one adds to it. New motion still shows up as usual.
Read the marked fields directly each frame. Adding another smoothing step would make the hook lag.
Unmarked floating-point fields still blend between ticks but can jump on a correction.

An object that another player's late input spawned eases the same way, from the values the marked fields had in the tick
that made it.

If you use sharding or a prediction range, a marked 2D or 3D position can also determine where the entity is.
The first eligible position takes priority over the transform. Mark the entity's world position first if you
also track a local offset like the crane tip.

Each marker goes on the line above its field.
For a teleport, call `Simulated.snap(self)` (or `Simulated.snap(other)` / `Simulated.snap(field)`) in the match to clear the error and show the new pose immediately.

## Make corrections softer or sharper

The **correction smoothing** says how softly an object moves to its right place after a wrong prediction: `1`, the default,
adapts to the player's ping, `2` takes twice as long and `0` jumps at once. It covers everything the simulation smooths and
changes only what this machine shows, so each player can have their own.

```gdscript
extends HSlider

func _ready() -> void:
	value_changed.connect(func(value: float) -> void: Purr.correction_smoothing = value)
```

The value it starts with is **Project Settings > Cheetah > Correction Smoothing**.

## Reacting when a field changes

To run code when a simulated field changes, bind a field-change handler instead of polling the previous value. It runs in the match, or on this machine when it hears the change.

```gdscript
class_name Forge
extends SimulatedIdentity

var heat := 0.0
var transitions := 0


#@on_changed(heat)
func _on_heat_changed(old_heat: float, new_heat: float) -> void:
	if new_heat > old_heat:
		transitions += 1


#@on_changed(heat) @local @verified
func _on_heat_verified(old_heat: float, new_heat: float) -> void:
	if new_heat >= 100.0 and old_heat < 100.0:
		(get_node("OverheatSound") as AudioStreamPlayer3D).play()
```

A field-change handler accepts `()`, `(newValue)`, or `(oldValue, newValue)` matching the watched field's type (numbers, booleans, enums, vectors, rotations, colors, entities, or plain structs).

## A line left in the match

In the match's code, a line that reaches Godot's nodes (an `AnimationPlayer`, an `AudioStreamPlayer3D`, a `Control`) is refused at its line.

```gdscript
func _hurt(amount: int) -> void:
	hp -= amount
	(get_node("AnimationPlayer") as AnimationPlayer).play("hit")   # refused: put it in Simulated.view(func(): ...),
	                                                               # a function with #@on(damaged) @local, or _process
```

## A View with a name

A function with `#@view_call` above it is a View you call: where the match's code calls it, the call is a `Simulated.view(func(): ...)` around that
call. Write it for an effect several places start, or one with more than a line to it.

- Its body is this machine's, as a View's lambda is: it reaches Godot's nodes (an `AnimationPlayer`, an `AudioStreamPlayer3D`, a `Control`) and changes nothing of the match.
- Its arguments are worked out in the match, at the call, and handed to it: numbers, bools, text, enums and vectors.
  A parameter's default is sent where the call leaves it out.
- Called on another script that extends `SimulatedIdentity` (or one of the simulated bodies)'s object, it runs on that object, on each machine that shows it.
- A static one needs no object: call it from any of the match's code.
- `#@view_call @verified` waits until the server has confirmed the tick, at every call.
- Called from this machine's own code (a `_process`, a function with `#@on(<signal>) @local` above it, a View's lambda), it is a plain call.
- It returns nothing.

Another script that extends `SimulatedIdentity` (or one of the simulated bodies)'s object is an argument it takes, too.

It is local code, so its name starts with `_`, and each parameter has a type. A static one is called by its class,
`Knight._flash(...)`.

A parameter's default is a literal (`1`, `0.5`, `true`, `"hit"`).

```gdscript
class_name Knight
extends SimulatedIdentity

signal damaged(amount: int)

var hp := 10
var title := "Knight"
var rival: Knight


#@on(damaged)
func _hurt(amount: int) -> void:                       # the match
	hp -= amount
	_play_hit(amount)                                  # a View: this knight's node, on each machine
	if rival != null:
		rival._cheer(0.5)                              # ...the other knight's node
	Knight._flash(title, hp)                           # ...no node
	if hp <= 0:
		_play_death()


#@view_call   # a View where the match's code calls it
func _play_hit(amount: int) -> void:                   # plain GDScript: Godot's nodes, this machine
	(get_node("AnimationPlayer") as AnimationPlayer).play("stagger" if amount > 3 else "hit")


#@view_call
func _cheer(loud: float) -> void:
	(get_node("Cheer") as AudioStreamPlayer3D).play(loud)


#@view_call
static func _flash(who: String, left: int) -> void:
	print(who, " at ", left)


#@view_call @verified   # ...once the server confirmed the tick
func _play_death() -> void:
	(get_node("DeathScreen") as Control).show()
```

## Static views

A static view runs once per matching entity each frame. All its component parameters come from the same
entity. If one is missing, the view skips that entity. The class containing the method adds no filter.
Keep simulation changes in ticks, commands or simulated events.

On a `SimulatedSystem`, use `static func _process(delta: float, knight: Knight, hp: Health) -> void:`
to read each knight with a `Health` component. You can omit the frame delta.

To hear a knight's signal from a static system, name it by its class: `#@on(Knight.damaged)`. The function
takes the signal's arguments first, then components from the knight that sent it.
The sending node also goes after the signal's arguments. For example, if a basket emits two
integers, a system can take them alongside two components with
`static func store(a: int, b: int, basket: Basket, apple: Apple, pear: Pear) -> void:`.

```gdscript
class_name KnightEffects
extends SimulatedSystem


#@on(Knight.damaged) @local
static func show_damage(amount: int, knight: Knight) -> void:
	print(knight.name, " took ", amount, " damage")
```

Leave out `@local` for match logic, or add `@verified` for confirmed events.

## What a view doesn't do

A view shows; it doesn't move, switch off or make what the match holds.

`_process`, `Simulated.view(func(): ...)` and functions with `@local` above them
are this machine's code: change the match's fields and nodes' places in simulated functions, never
there. Move a child that only shows (a mesh with no script).
