// A [Worker] and the methods that await it, as plain C# runs them. A game's C# is compiled
// against the package's API, loaded and run here, so what is tested is the package's PurrTask.cs itself: with no game
// running a worker's call does its work at the call, an `async PurrTask` method runs to its first wait as it is called
// and goes on from there when what it awaits is done, and one that is cancelled, or whose object shows another entity
// by then, never goes on, nor does what awaits it. A running game's workers are the weaver's tests (unity/tests/weaver).

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;

static partial class Program
{
    const string WorkersGame = """
        using System;
        using System.Collections.Generic;
        using System.Reflection;
        using System.Runtime.CompilerServices;
        using PurrNet.Cheetah;

        // Something to wait for that the test ends when it chooses, as a frame would
        public sealed class Gate : INotifyCompletion
        {
            Action waiting;
            public bool IsCompleted => false;
            public Gate GetAwaiter() => this;
            public void GetResult() { }
            public void OnCompleted(Action continuation) => waiting += continuation;
            public bool Waited => waiting != null;
            public void Open() { var all = waiting; waiting = null; all?.Invoke(); }
        }

        public struct ChunkInput { public List<int> voxels; public int? scale; }
        public struct ChunkMesh { public int sum; }

        public class Chunk : SimulatedIdentity
        {
            [Local] public ChunkMesh mesh;
            [Local] public int steps;
            public static readonly Gate Frame = new Gate();

            [Worker] static PurrTask<ChunkMesh> BuildMesh(ChunkInput input)
            {
                int sum = input.scale ?? 0;
                foreach (int v in input.voxels) sum += v;
                return new ChunkMesh { sum = sum };
            }
            [Worker] static PurrTask<int> Fails(int value) => throw new InvalidOperationException("no mesh " + value);
            [Worker(WorkerPriority.Background)] static PurrTask<int> Add(int a, int b) => a + b;
            [Worker] static PurrTask<int?> Found(int at) { if (at < 0) return null; return at; }

            [View] public async PurrTask Show(ChunkInput source)
            {
                steps = 1;
                mesh = await BuildMesh(source);
                steps = 2;
            }
            public async PurrTask Later(ChunkInput source)
            {
                steps = 1;
                await Frame;
                mesh = await BuildMesh(source);
                steps = 2;
            }
            public async PurrTask Outer(ChunkInput source)
            {
                await Later(source);
                steps = 3;
            }
            async PurrTask<int> Sum() => await Add(2, 3).With(WorkerPriority.Urgent) + (await Found(4) ?? 0) + (await Found(-1) ?? 10);
            public async PurrTask Sums() { steps = await Sum(); }
            public async PurrTask Caught()
            {
                try { await Fails(4); }
                catch (InvalidOperationException e) { steps = e.Message == "no mesh 4" ? 40 : 41; }
            }
            public async PurrTask Kept()
            {
                var task = Add(1, 1);
                task.Cancel(); // Done already: nothing to stop
                steps = await task;
            }
        }

        public static class Check
        {
            static void Shows(Chunk chunk, ulong birth) =>
                typeof(SimulatedIdentity).GetField("shown", BindingFlags.Instance | BindingFlags.NonPublic).SetValue(chunk, new Entity(birth, 1));

            static ChunkInput Input() => new ChunkInput { voxels = new List<int> { 1, 2 }, scale = 100 };

            public static List<string> Run()
            {
                var problems = new List<string>();
                void Is(string what, object got, object wanted) { if (!Equals(got, wanted)) problems.Add($"{what}: {got}, not {wanted}"); }

                // With no game running a worker's work is done at its call, so what awaits it never waits
                var chunk = new Chunk();
                Shows(chunk, 1);
                chunk.Show(Input());
                Is("a view that awaits a worker runs to its end with no game", chunk.steps, 2);
                Is("...with the worker's result", chunk.mesh.sum, 103);
                chunk.Sums();
                Is("an async PurrTask<int> gives its value, and a worker's `null` is none", chunk.steps, 19);
                chunk.Caught();
                Is("what a worker throws is thrown at the await", chunk.steps, 40);
                chunk.Kept();
                Is("a task that is done is awaited after a Cancel that stops nothing", chunk.steps, 2);

                // A method that waits goes on when what it waits for is done, and what awaits it after it
                chunk.mesh = default;
                chunk.Outer(Input());
                Is("the method runs to its first wait as it is called", chunk.steps, 1);
                Chunk.Frame.Open();
                Is("what awaits the method goes on after it", chunk.steps, 3);
                Is("...which went on itself", chunk.mesh.sum, 103);

                // Its object shows another entity by then (the runner's pool): neither goes on
                chunk.mesh = default;
                chunk.Outer(Input());
                Shows(chunk, 2);
                chunk.steps = 0;
                Chunk.Frame.Open();
                Is("a method doesn't go on for an entity that is gone", chunk.mesh.sum, 0);
                Is("nor does what awaited it", chunk.steps, 0);

                // Cancelled: the same, and what it waited for is left alone
                var task = chunk.Outer(Input());
                task.Cancel();
                chunk.steps = 0;
                Chunk.Frame.Open();
                Is("a cancelled method doesn't go on", chunk.steps, 0);
                Is("...nor what it awaited", chunk.mesh.sum, 0);
                return problems;
            }
        }
        """;

    static List<string> WorkersProblems()
    {
        var game = CSharpCompilation.Create("WorkersGame", new[] { CSharpSyntaxTree.ParseText(WorkersGame, new CSharpParseOptions(LanguageVersion.Preview)) }, References(),
            new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
        using var image = new MemoryStream();
        var emitted = game.Emit(image);
        if (!emitted.Success)
            return emitted.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error).Select(d => d.ToString()).ToList();
        try
        {
            return (List<string>)Assembly.Load(image.ToArray()).GetType("Check").GetMethod("Run").Invoke(null, null);
        }
        catch (TargetInvocationException e)
        {
            return new List<string> { e.InnerException.ToString() };
        }
    }
}
