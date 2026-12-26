<!-- Written by the framework's docs tool from its shared page random.md: edit that page and write it again, not this file. -->

# Random numbers

In simulated code, the engine's own random calls give the match's numbers: every machine rolls the same ones, and a
rollback replays the same values. The server seeds each match as it starts, so separate matches can roll differently.

A guest can replay the same rolls. To keep a deal private, keep both the deal and its source off
the guest. See [predicting without a secret](visibility.md#predicting-without-a-secret).

The world hash covers the match's state. If the game never uses the match seed (no match rolls, seed reads or
generator fields in match state), the seed is left out of that state. Two solo runs with the same build, starting
state and inputs can then have identical hashes at the same tick. To try the random calls, record the rolls
themselves. A single roll can repeat even with different seeds.

```gdscript
class_name Wanderer
extends SimulatedIdentity

@export var arena_half_size := 8.0
var target := Vector3.ZERO
var kind := 0
var bonus := false


func _ready() -> void:
	Simulated.on(tick, _pick)


func _pick(_delta: float) -> void:
	target = Vector3(randf_range(-arena_half_size, arena_half_size), 0.0, randf_range(-arena_half_size, arena_half_size))
	kind = randi_range(0, 2)          # 0, 1 or 2: both ends in, as Godot's
	bonus = randf() < 0.05
```

`randf()`, `randi()`, `randf_range(from, to)` and `randi_range(from, to)` roll the match's numbers. `randomize()`,
`seed()`, `randfn()`, `rand_from_seed()` and `RandomNumberGenerator` are refused in simulated code (PGD0020): the
match seeds itself.

## A number from a position

A hash turns a value into a whole number, the same on every machine and every time the game starts. Use one to give
each cell of a map its own look or loot, without keeping it:

```gdscript
class_name Tile
extends SimulatedIdentity

var cell := Vector3i.ZERO
var look := 0


func _ready() -> void:
	Simulated.on(tick, _pick)


func _pick(_delta: float) -> void:
	look = hash(cell) % 6             # 0 to 5
```

`hash()` takes an `int`, a `float`, a `bool`, a vector, a `Quaternion` or a `Color`, and gives 0 to 2147483647. In
simulated code the number is the match's, and isn't the one `hash()` gives in a view.

Positions that look equal can differ slightly, and then their hashes have nothing in common. Hash a cell of whole
numbers instead of a position.

## What only this machine shows

In this machine's code, a `_process`, a function connected with `Simulated.local(<signal>, fn)` in `_ready` or a View, the same calls are the engine's own: each
machine rolls its own numbers. Use them for what only shows, such as a particle's jitter or which of three hit
sounds plays.
