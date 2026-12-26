---
title: Long work on another thread
features: [workers]
---

Building a chunk's mesh or a large level can take longer than a frame. Put that work in a {{worker}} and it runs on
another thread. Calling it starts it, and `await` gives you what it made. You can use it in a menu, an editor tool,
or a view. You don’t need a running match.

**Build the game first.** A worker needs its compiled code, even in the editor. If the code is missing or the
arguments have changed, rebuild the Cheetah game. The call won’t run the original method on the caller’s thread.

The worker gets a copy of the inputs when you call it. You can immediately reuse your array. To keep the worker’s
changes, return the array and use the result of `await`. A call started before a match can finish after the match
starts. On the web, enable cross-origin isolation so the browser can start WebAssembly threads.

```csharp unity
using System.Collections.Generic;

public struct ChunkInput
{
    public int seed;
    public int size;
}

public struct ChunkMesh
{
    public List<Vector3> vertices;
    public List<int> triangles;
}

public class Chunk : SimulatedIdentity
{
    public int seed = 1;
    public MeshFilter filter;
    [Local] public int built;

    // Another thread. It only has what you pass it
    [Worker]
    static PurrTask<ChunkMesh> BuildMesh(ChunkInput input)
    {
        var mesh = new ChunkMesh { vertices = new List<Vector3>(), triangles = new List<int>() };
        for (int z = 0; z <= input.size; z++)
            for (int x = 0; x <= input.size; x++)
                mesh.vertices.Add(new Vector3(x, Mathf.Sin(input.seed + x * 0.1f) * Mathf.Cos(z * 0.1f) * 4f, z));
        for (int z = 0; z < input.size; z++)
            for (int x = 0; x < input.size; x++)
            {
                int i = z * (input.size + 1) + x;
                mesh.triangles.AddRange(new[] { i, i + input.size + 1, i + 1, i + 1, i + input.size + 1, i + input.size + 2 });
            }
        return mesh;
    }

    // This machine's code. A view that waits isn't called again until it is done
    [View]
    async PurrTask Show()
    {
        if (built == seed) return;
        int from = seed;
        var made = await BuildMesh(new ChunkInput { seed = from, size = 32 });

        // Back on Unity's thread, so Unity's objects work again
        var mesh = new Mesh();
        mesh.SetVertices(made.vertices);
        mesh.SetTriangles(made.triangles, 0);
        mesh.RecalculateNormals();
        filter.mesh = mesh;
        built = from;
    }
}
```

```gdscript godot file=terrain.gd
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

```csharp godot-csharp file=Chunk.cs
using System.Collections.Generic;

public struct ChunkInput
{
    public int Seed;
    public int Size;
}

public partial class Chunk : SimulatedIdentity
{
    public int Seed = 1;
    [Local] public int Built;

    // Another thread. It only has what you pass it
    [Worker]
    static PurrTask<List<Vector3>> BuildPoints(ChunkInput input)
    {
        var points = new List<Vector3>();
        for (int z = 0; z <= input.Size; z++)
            for (int x = 0; x <= input.Size; x++)
                points.Add(new Vector3(x, Mathf.Sin(input.Seed + x * 0.1f) * Mathf.Cos(z * 0.1f) * 4f, z));
        return points;
    }

    // This machine's code. A view that waits isn't called again until it is done
    [View]
    async PurrTask Show()
    {
        if (Built == Seed) return;
        int from = Seed;
        var points = await BuildPoints(new ChunkInput { Seed = from, Size = 32 });

        // Back on Godot's main thread, so nodes work again
        GetNode<TerrainModel>("Ground").ShowPoints(points, 32);    // a plain Godot script of yours
        Built = from;
    }
}
```

```ts web
import { local, Simulated, Vec3, view, worker, type i32 } from "@purrnet/cheetah";
import type { Object3D } from "three";
import { showMesh } from "./mesh.js";

// A struct is a type of fields
export type ChunkInput = { seed: i32; size: i32 };
export type ChunkMesh = { vertices: Vec3[]; triangles: i32[] };

export class Chunk extends Simulated {
    seed: i32 = 1;
    @local built: i32 = 0;

    // Another thread. It only has what you pass it
    @worker static async buildMesh(input: ChunkInput): Promise<ChunkMesh> {
        const mesh: ChunkMesh = { vertices: [], triangles: [] };
        for (let z: i32 = 0; z < input.size; z++) {
            for (let x: i32 = 0; x < input.size; x++) {
                mesh.vertices.push(new Vec3(x, Math.sin(input.seed + x * 0.1) * Math.cos(z * 0.1) * 4, z));
                mesh.triangles.push(z * input.size + x);
            }
        }
        return mesh;
    }

    // This machine's code. A view that waits isn't called again until it is done
    @view async show(model: Object3D) {
        if (this.built === this.seed) return;
        const from = this.seed;
        const made = await Chunk.buildMesh({ seed: from, size: 32 });

        // Back on the page's thread, so the page's objects work again
        showMesh(model, made.vertices, made.triangles);
        this.built = from;
    }
}
```

```gdscript godot support file=terrain_model.gd
class_name TerrainModel
extends MeshInstance3D

func show_heights(_heights: PackedFloat32Array, _size: int) -> void:
	pass
```

```csharp godot-csharp support file=TerrainModel.cs
using System.Collections.Generic;

public partial class TerrainModel : MeshInstance3D
{
    public void ShowPoints(List<Vector3> points, int size) { }
}
```

```ts web support file=mesh.ts
export function showMesh(_model: object, _vertices: { x: number; y: number; z: number }[], _triangles: number[]) {}
```

## What to know

- **The worker gets copies.** Changing a list after you pass it doesn't affect the worker. Large lists take time to
  copy, so pass only what it needs.
- **A worker is written like simulated code.** It can't use {{engine-objects}}, the match, the clock, random numbers
  or fields that change. Read what you need first and pass it in. Math, vectors and logging are fine. The error names
  the line.
- **A worker returns what it made**, and only that comes back.
- **What a worker and the match both need** goes in a plain helper both call. A worker itself is only awaited.
- **If the game is built again while a worker runs**, the new build starts it again with the same values, and the
  `await` goes on with its result.

:::unity godot-csharp
- **A worker takes and returns values**: numbers, text, structs, arrays, lists, dictionaries, sets, and `T?` for one
  that may find nothing.
- **A worker returns `PurrTask<T>` and isn't `async`.** Write `return mesh;` and the caller awaits it.
- **If the object is destroyed or starts showing another entity, the result is dropped** and the method doesn't go
  on. A view is called again for the new entity.
:::

:::unity
- **An object shows another entity after its own goes** (the pool). `built` above is `[Local]`, so it is the new
  entity's. It starts at zero even if both entities need version 1. The view builds once for that version and
  keeps the marker across frames. A late result from the old view cannot set the new entity's marker.
  When a chunk unloads, the view stops waiting. If no other waiter needs the task, pending work is
  cancelled and a running worker stops at a safe point. Code after the `await` cannot clean up the old view.
  The GameObject still holds the old `filter.mesh` until you replace it. Release it in `OnDisable`
  ([What only this machine shows](views.md)).
:::

:::godot
- **A worker takes and returns values**: `bool`, `int`, `float`, `String`, enums, vectors, `Quaternion`, `Color`,
  a `class` written in the script with fields of those, packed arrays, `Array[T]` and `Dictionary[K, V]` of those. It
  takes up to 8, and gets copies.
- **Any function of a simulated script can be a worker**: the one named first in `Simulated.worker(...)`. From another
  script, start a `static func` by its class: `await Simulated.worker(Terrain.label, "Hills", 7)`.
- **If the node is freed while it waits, the result is dropped** and the code after `await` doesn't run.
- **A missing worker reports an error and returns `null`.** The handle form emits `done` with `null` on a later frame.
:::

:::web
- **A worker takes and returns values**: numbers, booleans, strings, enums, `Vec2`, `Vec3`, `Int3`, `Quat`,
  `PlayerID`, structs, and arrays, `Map`s and `Set`s of them. A struct is a type of fields:
  `type ChunkInput = { seed: i32; size: i32 }`, and a plain object on the page.
- **A worker is `static async` and says what it returns**: `Promise<ChunkMesh>`.
- **Before `Simulation.load(game)`** the first call loads the compiled program. A missing worker rejects the Promise (`PWB0018`).
- **A view goes on after its `await` even if its object is gone by then.** Check `this.alive` before showing.
:::

## Where you can await one

- A {{view-method}}.
- A {{local-handler}}, once for each event this machine hears.
- Your own code outside the match: a button, a menu, a tool.

Simulated code can't start one, because each machine would finish at a different time. For a level that must be the
same for everyone, build it in simulated code from the match's seed ([Procedural geometry](geometry.md)).

:::unity
A `[View]`, `[View, Native]` or `[On<T>, Local]` method that waits is marked `async PurrTask`. Plain Unity code needs
no mark:

```csharp unity fragment
async void OnClick() { preview.mesh = ToMesh(await Chunk.BuildMesh(input)); }
```
:::

:::godot-csharp
A `[View]` or `[On<T>, Local]` method that waits is marked `async PurrTask`. Any node's own code needs no mark:

```csharp godot-csharp fragment
public async void OnPressed() { Preview.ShowPoints(await Chunk.BuildPoints(input), 32); }
```

Godot calls `_Process` itself, every frame, also while an earlier call still waits. Use a `[View]` for work that
must not start twice.
:::

:::godot
Godot calls `_process` itself, every frame, also while an earlier call still waits. Keep a flag, as `_building`
above, so the same work doesn't start twice.
:::

:::web
A `@view` that waits is marked `async`. The page's own code awaits a worker like any promise:

```ts web fragment
button.onclick = async () => {
    const made = await Chunk.buildMesh({ seed: 7, size: 32 });
    showMesh(preview, made.vertices, made.triangles);
};
```
:::

## Priority and stopping

```csharp unity fragment
[Worker(WorkerPriority.Background)]                         // every call of this worker, unless one says its own
static PurrTask<int> CountTrees(int seed) { ... }

var task = BuildMesh(input).With(WorkerPriority.Urgent);    // this call
task.Cancel();                                              // one that waits never starts; one that runs stops soon
```

```gdscript godot fragment
func _ready() -> void:
	Simulated.worker_priority(count_trees, Simulated.BACKGROUND)     # every start of it, unless one says its own

var task := Simulated.start_worker(build_heights, world_seed, 32)    # a handle to this start
task.priority = Simulated.URGENT                                     # this start
task.cancel()                                                        # one that waits never starts; one that runs stops soon
_heights = await task.done                                           # what it made, on a later frame
```

```csharp godot-csharp fragment
[Worker(WorkerPriority.Background)]                         // every call of this worker, unless one says its own
static PurrTask<int> CountTrees(int seed) { ... }

var task = BuildPoints(input).With(WorkerPriority.Urgent);  // this call
task.Cancel();                                              // one that waits never starts; one that runs stops soon
```

```ts web fragment
@worker({ priority: "background" })                         // every call of this worker, unless one says its own
static async countTrees(seed: i32): Promise<i32> { ... }

const task = Workers.start(Chunk.buildMesh, { priority: "urgent" }, input);   // a task for this call
task.cancel();                                              // one that waits never starts; one that runs stops soon
const made = await task;                                    // a task is awaited like a promise
```

Urgent work starts before normal work, and background work last. What awaits a cancelled task never goes on.

:::godot
`await Simulated.worker(...)` is unchanged; `Simulated.start_worker` is for a start you want to hurry or stop. `done`
comes on a later frame than the start, so code that didn't await in time reads `task.finished` and `task.value`.
:::

:::web
The plain call, `await Chunk.buildMesh(input)`, is unchanged; `Workers.start` is for a call you want to hurry or
stop. `task.setPriority("urgent")` moves one that still waits for a thread. A `@view` that awaited a cancelled task
is called again.
:::
