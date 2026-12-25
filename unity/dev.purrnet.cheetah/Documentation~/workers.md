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

## What to know

- **The worker gets copies.** Changing a list after you pass it doesn't affect the worker. Large lists take time to
  copy, so pass only what it needs.
- **A worker is written like simulated code.** It can't use Unity's objects or plain C# (an `Animator`, an `AudioSource`, a UI panel, a plain script), the match, the clock, random numbers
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

- **An object shows another entity after its own goes** (the pool). `built` above is `[Local]`, so it is the new
  entity's. It starts at zero even if both entities need version 1. The view builds once for that version and
  keeps the marker across frames. A late result from the old view cannot set the new entity's marker.
  When a chunk unloads, the view stops waiting. If no other waiter needs the task, pending work is
  cancelled and a running worker stops at a safe point. Code after the `await` cannot clean up the old view.
  The GameObject still holds the old `filter.mesh` until you replace it. Release it in `OnDisable`
  ([What only this machine shows](views.md)).

## Where you can await one

- A `[View]` method.
- A method marked `[On<T>, Local]`, once for each event this machine hears.
- Your own code outside the match: a button, a menu, a tool.

Simulated code can't start one, because each machine would finish at a different time. For a level that must be the
same for everyone, build it in simulated code from the match's seed ([Procedural geometry](geometry.md)).

A `[View]`, `[View, Native]` or `[On<T>, Local]` method that waits is marked `async PurrTask`. Plain Unity code needs
no mark:

```csharp
async void OnClick() { preview.mesh = ToMesh(await Chunk.BuildMesh(input)); }
```

## Priority and stopping

```csharp
[Worker(WorkerPriority.Background)]                         // every call of this worker, unless one says its own
static PurrTask<int> CountTrees(int seed) { ... }

var task = BuildMesh(input).With(WorkerPriority.Urgent);    // this call
task.Cancel();                                              // one that waits never starts; one that runs stops soon
```

Urgent work starts before normal work, and background work last. What awaits a cancelled task never goes on.
