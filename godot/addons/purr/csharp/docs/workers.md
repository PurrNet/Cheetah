<!-- Written by the framework's docs tool from its shared page workers.md: edit that page and write it again, not this file. -->

# Long work on another thread

Building a chunk's mesh or a large level can take longer than a frame. Put that work in a `[Worker]` method and it runs on
another thread. Calling it starts it, and `await` gives you what it made. You can use it in a menu, an editor tool,
or a view. You don’t need a running match.

**Build the game first.** A worker needs its compiled code, even in the editor. If the code is missing or the
arguments have changed, rebuild the Cheetah game. The call won’t run the original method on the caller’s thread.

The worker gets a copy of the inputs when you call it. You can immediately reuse your array. To keep the worker’s
changes, return the array and use the result of `await`. A call started before a match can finish after the match
starts. On the web, enable cross-origin isolation so the browser can start WebAssembly threads.

```csharp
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

## What to know

- **The worker gets copies.** Changing a list after you pass it doesn't affect the worker. Large lists take time to
  copy, so pass only what it needs.
- **A worker is written like simulated code.** It can't use Godot's nodes or plain C# (an `AnimationPlayer`, an `AudioStreamPlayer3D`, a `Control`, a plain script), the match, the clock, random numbers
  or fields that change. Read what you need first and pass it in. Math, vectors and logging are fine. The error names
  the line.
- **A worker returns what it made**, and only that comes back.
- **What a worker and the match both need** goes in a plain helper both call. A worker itself is only awaited.
- **If the game is built again while a worker runs**, the new build starts it again with the same values, and the
  `await` goes on with its result.

- **A worker takes and returns values**: numbers, text, structs, arrays, lists, dictionaries, sets, and `T?` for one
  that may find nothing.
- **A worker returns `PurrTask<T>` and isn't `async`.** Write `return mesh;` and the caller awaits it.
- **If the object is destroyed or starts showing another entity, the result is dropped** and the method doesn't go
  on. A view is called again for the new entity.

## Where you can await one

- A `[View]` method (or unmarked `_Process`).
- A method marked `[On<T>, Local]`, once for each event this machine hears.
- Your own code outside the match: a button, a menu, a tool.

Simulated code can't start one, because each machine would finish at a different time. For a level that must be the
same for everyone, build it in simulated code from the match's seed ([Procedural geometry](geometry.md)).

A `[View]` or `[On<T>, Local]` method that waits is marked `async PurrTask`. Any node's own code needs no mark:

```csharp
public async void OnPressed() { Preview.ShowPoints(await Chunk.BuildPoints(input), 32); }
```

Godot calls `_Process` itself, every frame, also while an earlier call still waits. Use a `[View]` for work that
must not start twice.

## Priority and stopping

```csharp
[Worker(WorkerPriority.Background)]                         // every call of this worker, unless one says its own
static PurrTask<int> CountTrees(int seed) { ... }

var task = BuildPoints(input).With(WorkerPriority.Urgent);  // this call
task.Cancel();                                              // one that waits never starts; one that runs stops soon
```

Urgent work starts before normal work, and background work last. What awaits a cancelled task never goes on.
