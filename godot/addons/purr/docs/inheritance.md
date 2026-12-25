<!-- Written by the framework's docs tool from its shared page inheritance.md: edit that page and write it again, not this file. -->

# Simulated classes under other classes

A script that extends `SimulatedIdentity` (or one of the simulated bodies) can derive from another simulated class, abstract ones included. Override its methods, call the
base's body, find every object of the base and test which class one is, as you would anywhere else.

Here the base, `Pickup`, is abstract. It has a method each class under it gives a body, and a tick method a class may
override. A coin gives its own points; a jump boost gives one point, and overrides the tick: it calls the base's body
first, then bobs.

```gdscript
class_name Pickup
extends SimulatedIdentity


func _ready() -> void:
	Simulated.on(tick, _spin)


func points() -> int:
	return 0


func _spin(delta: float) -> void:
	rotate_y(delta)
```

The coin, in a file of its own:

```gdscript
class_name Coin
extends Pickup

@export var bonus_points := 5


func points() -> int:
	return bonus_points
```

The jump boost, in a file of its own:

```gdscript
class_name JumpBoost
extends Pickup

@export var duration := 5.0


func points() -> int:
	return 1


func _spin(delta: float) -> void:
	super(delta)                                  # Pickup's turn, then a bob of its own
	position.y += sin(Match.time * 3.0) * 0.01
```

A collector finds every pickup near it, whichever class it is:

```gdscript
class_name Collector
extends SimulatedIdentity

var score := 0
var boosted := 0.0


func _ready() -> void:
	Simulated.on(tick, _collect)


func _collect(_delta: float) -> void:
	for pickup: Pickup in Simulated.find_all(Pickup):        # every Coin and every JumpBoost
		if pickup.global_position.distance_to(global_position) > 1.0:
			continue
		score += pickup.points()                              # the Coin's or the JumpBoost's
		if pickup is JumpBoost:
			boosted = (pickup as JumpBoost).duration
		pickup.queue_free()
```

## How it works in the match

- **Each class holds the fields it declares.** A `Coin` holds its own fields and `Pickup`'s, and is found as both.
- **Finding the base finds every class under it**: a search for `Pickup`, in simulated code and in this machine's code,
  gives every `Coin` and every `JumpBoost`. Test which one it is as your language does, and read the class's own
  fields after the test.
- **An override runs for the objects of its class**, both where the base's own code calls the method and where it is
  called through a reference of the base's type. Which body runs is known when the game is built, so a call costs what
  a plain call does; only a call through a reference tests the object's class.
- **An override calls the base's body** where it wants it, before its own lines, after them, or not at all.
- **This machine's code is inherited too**: the base's views and local handlers run for the classes under it, an
  override in its place.

A script extends a simulated script by its `class_name` (`extends Pickup`) or by its file
(`extends "res://pickup.gd"`). What the base registers in `_ready()` holds for the scripts under it: a script that
writes `_spin` again replaces the base's function for its own nodes, and the base's `Simulated.on(tick, _spin)` calls
it. A script under another may have a `_ready()` of its own for what only it registers.

## Refused

- **`super` of a function no script above has** (PGD0081).
- **A function that a command of the base reaches, written again under it** (PGD0080): a command is one for every
  script. Emit a signal in the command and handle it in a function each script writes again.
