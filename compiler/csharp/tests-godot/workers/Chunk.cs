// Long work on a worker thread: a [Worker] static method, written as the game's native
// worker and started by its call. It is awaited in a [View] and an [On<T>, Local] that wait, which are this machine's
// plain C#, and in a [View, Native] and a static [On<T>, Local], which are the simulation's local code: there the call
// is the simulation's own.
using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Workers", tickRate = 60)]

public struct Main : IScene { }
public struct Dug : IEvent { public int x; }

public struct ChunkInput { public int seed; public List<float> heights; public float? scale; }
public struct ChunkMesh { public List<Vector3> points; public int[] triangles; }

public static class Noise
{
    const float Scale = 0.1f;

    // What a worker calls is held to its rules: a constant, the simulation's math
    public static float At(int seed, int x) => Mathf.Sin(seed + x * Scale) * 3f;
}

public partial class Chunk : SimulatedIdentity
{
    public int seed = 1;
    [Local] public int built;
    [Export] Node3D model; // A child that only shows

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Chunk()).Send(new Dug { x = 2 });
    }

    [On<Dug>] void Dig(Dug dug) => seed += dug.x;

    // A private one: its calls start it all the same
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
        if (model != null) model.Position = mesh.points[0];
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

// Any node's own code awaits one too
public partial class Preview : Node
{
    public int ones;
    public async void Pressed() => ones = await Chunk.Count(new[] { 1, 1, 2 }, 1);
}
