// Long work on a worker thread: a [Worker] static method, written as the game's native
// worker and started by its call. It is awaited in a [View] and an [On<T>, Local] that wait, which are this machine's
// plain C#, and in a static [On<T>, Local], which is the simulation's local code: there the call is Purr's own.
using System.Collections.Generic;
using UnityEngine;
using PurrNet.Cheetah;

public struct Dug : IEvent { public int x; }

public struct ChunkInput { public int seed; public List<float> heights; public float? scale; }
public struct ChunkMesh { public List<Vector3> points; public int[] triangles; }

public static class Noise
{
    const float Scale = 0.1f;
    static readonly int Octaves = 3;

    // What a worker calls is held to its rules: a constant, a readonly static, the simulation's math
    public static float At(int seed, int x) => Mathf.Sin(seed + x * Scale) * Octaves;
}

public class Chunk : SimulatedIdentity
{
    public int seed = 1;
    public Transform model; // A child that only shows
    [Local] public int built;

    [On<Dug>] void Dig(Dug dug) => seed += dug.x;

    [Worker]
    static PurrTask<ChunkMesh> BuildMesh(ChunkInput input)
    {
        var mesh = new ChunkMesh { points = new List<Vector3>(), triangles = new int[3] };
        for (int x = 0; x < input.heights.Count; x++)
            mesh.points.Add(new Vector3(x, input.heights[x] + Noise.At(input.seed, x), 0) * (input.scale ?? 1));
        return mesh;
    }

    [Worker(WorkerPriority.Background)]
    public static PurrTask<int> Count(int[] cells, int kind)
    {
        int count = 0;
        foreach (int cell in cells) if (cell == kind) count++;
        return count;
    }

    // One that may find nothing
    [Worker]
    static PurrTask<int?> First(List<int> cells, int kind)
    {
        for (int i = 0; i < cells.Count; i++)
            if (cells[i] == kind) return i;
        return null;
    }

    // A view that waits isn't run again until it is done
    [View]
    async PurrTask Show()
    {
        if (built == seed) return;
        int from = seed;
        var mesh = await BuildMesh(new ChunkInput { seed = from, heights = new List<float> { 1, 2 } });
        model.localPosition = mesh.points[0];
        built = from + await Counted();
    }

    // A helper follows its callers: this one is plain C#, as the view is
    async PurrTask<int> Counted() => await Count(new[] { 1, 2, 1 }, 1).With(WorkerPriority.Urgent) - 2;

    // A native view that waits is the simulation's local code: a task for each entity, and none while one runs
    [Local] public List<int> near = new List<int>();

    [View, Native]
    async PurrTask Smooth()
    {
        if (near.Count == seed) return;
        int from = seed;
        int count = await Count(new[] { from, 1 }, 1);
        near.Clear();
        for (int i = 0; i < from; i++) near.Add(count);
    }

    [On<Dug>, Local]
    async PurrTask Shake(Dug dug)
    {
        var task = First(new List<int> { dug.x }, 1);
        if (dug.x < 0) task.Cancel();
        else built += await task ?? 0;
    }
}

public struct Tally : ISingleton { [Local] public int ones; [Local] public Entity last; }
public struct Crate : IComponent { public int kind; [Local] public int found; }

public static class Sounds
{
    public static int heard;

    // A static native view that waits: one task at a time...
    [View, Native]
    static async PurrTask Count(Tally tally)
    {
        tally.ones = await Chunk.Count(new[] { 1, tally.ones }, 1);
    }

    // ...and one for each entity where it takes a component of theirs
    [View, Native]
    static async PurrTask Find(Entity entity, Crate crate, Tally tally)
    {
        crate.found = await Chunk.Count(new[] { crate.kind }, tally.ones);
        if (crate.found > 9) tally.last = entity;
    }

    // The simulation's local code: the worker's call is written as it is awaited
    [On<Dug>, Local]
    static async PurrTask Heard(Dug dug)
    {
        int ones = await Chunk.Count(new[] { dug.x, 1 }, 1);
        // A task kept is cancelled, or awaited later
        PurrTask<int> twos = Chunk.Count(new[] { dug.x }, 2).With(WorkerPriority.Urgent);
        if (ones > 1) twos.Cancel();
        else Debug.Log(ones + await twos);
    }
}
