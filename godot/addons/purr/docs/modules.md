<!-- Written by the framework's docs tool from its shared page modules.md: edit that page and write it again, not this file. -->

# Logic that several scripts share

Write a piece of logic once, with the values it keeps, and use it in any script: a cooldown, a combo counter, a burn
that ticks down. It needs nothing special. It's a small type with fields and methods, held in a field of each script
that uses it.

Here it's a `class` inside a simulated script. The script that holds the shared ones extends `SimulatedIdentity` and is
on no node.

```gdscript
class_name Modules
extends SimulatedIdentity


class Cooldown:
	var length := 1.0
	var left := 0.0

	func _init(seconds: float) -> void:
		length = seconds

	func step() -> void:
		if left > 0.0:
			left -= Match.delta_time

	func use() -> bool:
		if left > 0.0:
			return false
		left = length
		return true
```

A turret reloads with one:

```gdscript
class_name Turret
extends SimulatedIdentity

var reload := Modules.Cooldown.new(0.4)
var shots := 0


func _ready() -> void:
	Simulated.on(tick, _fire)


func _fire(_delta: float) -> void:
	reload.step()
	if reload.use():
		shots += 1
```

A beacon has two:

```gdscript
class_name Beacon
extends SimulatedIdentity

var blink := Modules.Cooldown.new(1.0)
var alarm := Modules.Cooldown.new(10.0)
var lit := false
var alarms := 0


func _ready() -> void:
	Simulated.on(tick, _pulse)


func _pulse(_delta: float) -> void:
	blink.step()
	alarm.step()
	if blink.use():
		lit = not lit
	if alarm.use():
		alarms += 1
```

- **Its fields are the match's**, as the script's own are: predicted, rolled back and the same on every machine.
- **Nothing in it runs by itself.** Your function connected with `Simulated.on(tick, fn)` in `_ready` calls it, so the order is the one you read there. A cooldown whose
  step you never call never ends.
- **Each field is one of its own.** `blink` and `alarm` count apart, and so do two beacons.

The Inspector doesn't show a field of a class. Give the script an exported field, and set it as the node spawns:
`reload.length = reload_time`, in a function on `spawned`.

## One that uses others, and its object

One can hold another, and one can be handed the object it's on. Take the object as the base type, and any script can
use it. This one makes whatever has it hop:

```gdscript
class_name Hops
extends SimulatedIdentity


class Hop:
	var rest := Modules.Cooldown.new(2.0)
	var height := 0.5
	var hops := 0

	func step(owner: SimulatedIdentity) -> void:
		rest.step()
		if not rest.use():
			return
		hops += 1
		owner.position.y += height
```

A frog has one, and hands itself over:

```gdscript
class_name Frog
extends SimulatedIdentity

var hop := Hops.Hop.new()


func _ready() -> void:
	Simulated.on(tick, _move)


func _move(_delta: float) -> void:
	hop.step(self)
```

It can keep the object too, in a field of the same base type, and test which class it is.

Test it with `if owner is Frog:`, then read and change it as `(owner as Frog).hop`. The base type is
`SimulatedIdentity2D` in 2D.

**Moving the object through the parameter has a cost.** The game can't tell which object that is, so the method runs on
one thread. That's fine for a few objects. For thousands, give back how far to move, and let the script move itself.

## Many of them

Several go in an array, as any value does:

```gdscript
class_name Caster
extends SimulatedIdentity

var spells: Array[Modules.Cooldown] = [Modules.Cooldown.new(1.0), Modules.Cooldown.new(5.0)]
var casts := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	for spell in spells:
		spell.step()
		if spell.use():
			casts += 1
```

## Which way to share

| What you share | Write |
|---|---|
| Values and the code that changes them, in scripts with nothing else in common | A type like the ones on this page |
| A calculation that keeps nothing | A static function, called from anywhere |
| Fields and methods every script of a kind has | [A base class](inheritance.md) |
| Behavior that runs by itself on objects of many kinds | A script of its own on the object ([Code over many objects](scripts.md#code-over-many-objects)) |

## Refused

- **A shared class in a script that isn't simulated**, such as one that extends `RefCounted` (PGD0123): make the script
  extend `SimulatedIdentity`. It needs no node.
- **A class that extends another** (PGD0123): give it a field that holds one.
- **A `Callable` handed to a function** (PGD0056): give back what happened, as `use()` does.
