<!-- Written by the framework's docs tool from its shared page scriptable-objects.md: edit that page and write it again, not this file. -->

# Read-only data assets

What a weapon costs, how fast a machine runs, which prefab a spell makes: numbers a designer sets once, in an asset. Simulated
code reads them straight from it. When purr builds the game, each asset is baked into read-only data the match holds, the
same on every machine.

```gdscript
class_name MachineSpec
extends Resource

@export var base_speed := 6.0
@export var max_charge := 12
@export var label := "Kiln-Mk4"
@export var tier_multipliers: Array[float] = [1.0, 1.5, 2.25, 3.0]
@export var next: MachineSpec


func speed_at(tier: int) -> float:
	return base_speed * tier_multipliers[clampi(tier, 0, tier_multipliers.size() - 1)]
```

Make one in the FileSystem dock with **Create New > Resource**, saved as a `.tres` file, and a simulated class holds it in a
field, set in the Inspector:

```gdscript
class_name Forge
extends SimulatedIdentity

@export var spec: MachineSpec
@export var tier := 0
var effective_speed := 0.0


#@simulate
func _step(_delta: float) -> void:
	if spec == null:
		return
	effective_speed = spec.speed_at(tier)


#@command @with_ownership
func upgrade() -> void:
	if spec != null and spec.next != null:
		spec = spec.next
```

- **Which asset a field holds is the match's**: it can be changed, sent in a command, kept in a list and compared. A view reads
  the same field and gets the project's own asset, with its icon and its sounds.
- **What an asset has is read-only**: a simulated method that changes one is refused. What changes as the match runs goes in a
  field of your own.

- **Field types**: exported numbers and `bool`, `String`, vectors, quaternions and colors, enums, typed arrays of those
  (`Array[int]`), a `PackedScene` of a simulated class, and other Resources of yours. A texture or a sound can be there too, for
  a view to read. A `Dictionary` can be there, and simulated code can't read it.
- **A class simulated code reads has a `class_name`**. It may extend another of yours: a `Weapon` field can hold a `Sword`,
  `weapon.hit()` runs the sword's own `hit`, and `weapon is Sword`, `weapon as Sword` and `super()` work as in Godot.
- **A variable without `@export`** isn't saved in the file, so simulated code can't read it (PGD0208). Nor can it read one that
  starts with `_`, or has a getter.
- **A Resource only your views read** has none of these limits: it stays Godot's own. Hold it in a variable that starts with `_`.

## Find one by its path
`load` gives the Resource saved at a path, and the path can be worked out as the game runs. Keep a short id in the match and
there is no list to fill in: save a new `.tres` in the folder and code finds it.

```gdscript
class_name Locker
extends SimulatedIdentity

var chosen: MachineSpec


#@command @with_ownership
func choose(id: String) -> void:
	var spec: MachineSpec = load("res://machines/%s.tres" % id)
	if spec != null:
		chosen = spec
```

The type says which class to look for: `var spec: MachineSpec = load(path)`, or `load(path) as MachineSpec`. The path starts with
`res://`. Where no Resource of that class is saved, `load` gives null and the log names the path. A path written whole is checked
when the game builds. An export must have the files code can load: it stops and names the ones its preset leaves out.
