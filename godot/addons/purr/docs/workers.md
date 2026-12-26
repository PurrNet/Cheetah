<!-- Written by the framework's docs tool from its shared page workers.md: edit that page and write it again, not this file. -->

# Long work on another thread

> **Partly built in Godot** (Workers: long work on the game's worker threads, awaited by host code): `_process` keeps its own flag while it waits.

Building a chunk's mesh or a large level can take longer than a frame. Put that work in a function started with `Simulated.worker(fn, ...)` and it runs on
another thread. Calling it starts it, and `await` gives you what it made. You can use it in a menu, an editor tool,
or a view. You don’t need a running match.

**Build the game first.** A worker needs its compiled code, even in the editor. If the code is missing or the
arguments have changed, rebuild the Cheetah game. The call won’t run the original method on the caller’s thread.

The worker gets a copy of the inputs when you call it. You can immediately reuse your array. To keep the worker’s
changes, return the array and use the result of `await`. A call started before a match can finish after the match
starts. On the web, enable cross-origin isolation so the browser can start WebAssembly threads.

```gdscript
class_name Terrain
extends SimulatedIdentity

var world_seed := 1                      # the match's
var _heights: PackedFloat32Array         # `_`: this machine's
var _built := 0
var _building := false


# Another thread. It only has what you pass it
func build_heights(from_seed: int, size: int) -> PackedFloat32Array:
	var heights: PackedFloat32Array = []
	heights.resize(size * size)
	for z in range(size):
		for x in range(size):
			heights[z * size + x] = sin(from_seed + x * 0.1) * cos(z * 0.1) * 4.0
	return heights


# This machine's code. Godot calls it every frame, also while it waits: `_building` keeps it to one worker
func _process(_delta: float) -> void:
	if _building or _built == world_seed:
		return
	_building = true
	var from := world_seed
	_heights = await Simulated.worker(build_heights, from, 32)

	# Back on Godot's main thread, so nodes work again
	(get_node("Ground") as TerrainModel).show_heights(_heights, 32)
	_built = from
	_building = false
```

## What to know

- **The worker gets copies.** Changing a list after you pass it doesn't affect the worker. Large lists take time to
  copy, so pass only what it needs.
- **A worker is written like simulated code.** It can't use Godot's nodes (an `AnimationPlayer`, an `AudioStreamPlayer3D`, a `Control`), the match, the clock, random numbers
  or fields that change. Read what you need first and pass it in. Math, vectors and logging are fine. The error names
  the line.
- **A worker returns what it made**, and only that comes back.
- **What a worker and the match both need** goes in a plain helper both call. A worker itself is only awaited.
- **If the game is built again while a worker runs**, the new build starts it again with the same values, and the
  `await` goes on with its result.

- **A worker takes and returns values**: `bool`, `int`, `float`, `String`, enums, vectors, `Quaternion`, `Color`,
  a `class` written in the script with fields of those, packed arrays, `Array[T]` and `Dictionary[K, V]` of those. It
  takes up to 8, and gets copies.
- **Any function of a simulated script can be a worker**: the one named first in `Simulated.worker(...)`. From another
  script, start a `static func` by its class: `await Simulated.worker(Terrain.label, "Hills", 7)`.
- **If the node is freed while it waits, the result is dropped** and the code after `await` doesn't run.
- **A missing worker reports an error and returns `null`.** The handle form emits `done` with `null` on a later frame.

## Where you can await one

- A `_process`.
- A function connected with `Simulated.local(<signal>, fn)` in `_ready`, once for each event this machine hears.
- Your own code outside the match: a button, a menu, a tool.

Simulated code can't start one, because each machine would finish at a different time. For a level that must be the
same for everyone, build it in simulated code from the match's seed ([Procedural geometry](geometry.md)).

Godot calls `_process` itself, every frame, also while an earlier call still waits. Keep a flag, as `_building`
above, so the same work doesn't start twice.

## Priority and stopping

```gdscript
func _ready() -> void:
	Simulated.worker_priority(count_trees, Simulated.BACKGROUND)     # every start of it, unless one says its own

var task := Simulated.start_worker(build_heights, world_seed, 32)    # a handle to this start
task.priority = Simulated.URGENT                                     # this start
task.cancel()                                                        # one that waits never starts; one that runs stops soon
_heights = await task.done                                           # what it made, on a later frame
```

Urgent work starts before normal work, and background work last. What awaits a cancelled task never goes on.

`await Simulated.worker(...)` is unchanged; `Simulated.start_worker` is for a start you want to hurry or stop. `done`
comes on a later frame than the start, so code that didn't await in time reads `task.finished` and `task.value`.
