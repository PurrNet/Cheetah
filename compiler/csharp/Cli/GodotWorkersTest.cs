extern alias godotapi;
extern alias godotstubs;

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using PurrNet.Cheetah.CSharp;
using Gd = godotstubs::Godot;
using GApi = godotapi::PurrNet.Cheetah;

/// <summary>
/// A Godot C# game's [Worker]s, from the call to the result: a game compiled here with
/// the generator's interceptors, loaded and run against a stand-in for the Purr autoload. What the generator writes,
/// the method's own C# where no game runs, the game's worker where one does, a view that waits, another entity in the
/// node, a freed node, values the game refuses, <c>Cancel</c> and <c>With</c>.
/// </summary>
static class GodotWorkersTest
{
    const string Game = @"using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;
public struct Main : IScene { }
public struct Plan { public int seed; public List<float> heights; public float? scale; public string name; }
public struct Built { public List<Vector3> points; public int total; }
public partial class Chunk : SimulatedIdentity
{
    public int seed = 1;
    public int built, runs;
    [Worker]
    static PurrTask<Built> Build(Plan plan) => new Built { points = new List<Vector3>(), total = plan.seed * 2 };
    [Worker(WorkerPriority.Background)]
    public static PurrTask<int?> First(int[] cells, int kind)
    {
        for (int i = 0; i < cells.Length; i++) if (cells[i] == kind) return i;
        return null;
    }
    [View]
    async PurrTask Show()
    {
        runs++;
        if (built != 0) return;
        var made = await Build(new Plan { seed = seed, heights = new List<float> { 1, 2 }, name = ""rock"" });
        built = made.total + made.points.Count + (await First(new[] { 3, 4 }, 4).With(WorkerPriority.Urgent) ?? 100);
    }
}
public partial class Menu : Node
{
    public int got = -2;
    public PurrTask<int?> kept;
    public void Begin() { kept = Chunk.First(new[] { 7 }, 7); }
    public async void Click() { got = (await Chunk.First(new[] { 7 }, 7)) ?? -1; }
    public async void Keep() { kept = Chunk.First(new[] { 7 }, 7); got = (await kept) ?? -1; }
}
public static class Frames
{
    public static int shown, runs;
    [View] static async PurrTask Each(Chunk chunk)
    {
        if (chunk.seed != 8) return; // The one chunk the test shows it
        runs++;
        shown += (await Chunk.First(new[] { chunk.seed }, chunk.seed)) ?? 50;
    }
}
";

    // The Purr autoload, as PurrGodotBridge calls it (purr_runner.gd): what it was asked is kept for the test to answer
    sealed class Runner : Gd.Node
    {
        public bool Running = true;
        public readonly HashSet<string> Has = new HashSet<string>();
        public readonly List<(long Work, string Worker, int Priority, Gd.Collections.Array Values, Gd.Callable Done)> Started = new();
        public readonly List<long> Ended = new();
        public readonly List<(long Work, int Priority)> Moved = new();
        public bool Refuses;
        long next;

        public override Gd.Variant Get(Gd.StringName property) =>
            (string)property == "simulation" ? (Gd.Variant)(Gd.GodotObject)this : default; // (its own game, here)

        public override Gd.Variant Call(Gd.StringName method, params Gd.Variant[] args)
        {
            switch ((string)method)
            {
                case "is_running": return Running;
                case "has_worker": return Has.Contains(args[0].AsString());
                case "work_start":
                    if (Refuses) return 0L;
                    Started.Add((++next, args[0].AsString(), args[1].AsInt32(), args[2].Obj as Gd.Collections.Array, args[3].AsCallable()));
                    return next;
                case "work_end": Ended.Add(args[0].AsInt64()); return default;
                case "work_priority": Moved.Add((args[0].AsInt64(), args[1].AsInt32())); return default;
            }
            return default;
        }

        public void Done(int started, long state, Gd.Variant value) => Started[started].Done.Call(state, value);
    }

    static Gd.Variant Maybe(int value, bool there)
    {
        var d = new Gd.Collections.Dictionary();
        d["value"] = value;
        d["ok"] = there;
        return d;
    }

    static Gd.Variant BuiltOf(int total, int points)
    {
        var list = new Gd.Collections.Array();
        for (int i = 0; i < points; i++) list.Add(new Gd.Vector3(i, 0, 0));
        var d = new Gd.Collections.Dictionary();
        d["points"] = list;
        d["total"] = total;
        return d;
    }

    public static List<string> Problems(IEnumerable<MetadataReference> references)
    {
        var problems = new List<string>();
        void Check(bool ok, string message)
        {
            if (!ok) problems.Add(message);
        }

        // The game, with what the generator writes for its worker calls
        var parse = new CSharpParseOptions(LanguageVersion.Preview, preprocessorSymbols: new[] { "GODOT" })
            .WithFeatures(new[] { new KeyValuePair<string, string>("InterceptorsPreviewNamespaces", "PurrNet.Cheetah.Generated") });
        Compilation game = CSharpCompilation.Create("WorkersGame", new[] { CSharpSyntaxTree.ParseText(Game, parse, "Chunk.cs") }, references,
            new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
        CSharpGeneratorDriver.Create(new Generator().AsSourceGenerator()).WithUpdatedParseOptions(parse)
            .RunGeneratorsAndUpdateCompilation(game, out game, out _);
        string written = string.Join("\n", game.SyntaxTrees.Select(t => t.ToString()).Where(t => t.Contains("PurrGodotWorkerInterceptors")));
        Check(written.Contains("Workers.Start<global::Built>(\"Chunk_Build\", \"Chunk.Build\", 0, new object[] { plan })"),
            "the private worker's start isn't written: " + written);
        Check(written.Contains("Workers.Start<int?>(\"Chunk_First\", \"Chunk.First\", 2, new object[] { cells, kind })"),
            "the public worker's start, at its [Worker(...)]'s priority, isn't written: " + written);
        Check(!written.Contains("return own_") && !written.Contains("return global::Chunk.First(cells, kind);"),
            "private and public calls must both require compiled workers");

        using var bytes = new MemoryStream();
        var emitted = game.Emit(bytes);
        if (!emitted.Success)
        {
            problems.Add("the game with its interceptors doesn't compile: " + string.Join("; ", emitted.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error).Take(4)));
            return problems;
        }
        var assembly = Assembly.Load(bytes.ToArray());
        var chunkType = assembly.GetType("Chunk");
        var menuType = assembly.GetType("Menu");
        var frames = assembly.GetType("Frames");
        int Int(object of, string field) => (int)of.GetType().GetField(field).GetValue(of);
        int Static(string field) => (int)frames.GetField(field).GetValue(null);
        GApi.SimulatedIdentity Chunk(long birth, int seed)
        {
            var chunk = (GApi.SimulatedIdentity)Activator.CreateInstance(chunkType);
            chunk._PurrSetEntity(birth, 1L, true, 1L, true);
            chunkType.GetField("seed").SetValue(chunk, seed);
            return chunk;
        }

        var before = Gd.Engine.StandInMainLoop;
        try
        {
            void Refused(string why)
            {
                try { menuType.GetMethod("Begin").Invoke(Activator.CreateInstance(menuType), null); }
                catch (TargetInvocationException error) when (error.InnerException is InvalidOperationException failure &&
                    failure.Message.Contains("Chunk.First") && failure.Message.Contains(why)) { return; }
                Check(false, "a worker that can't start must be named, and say: " + why);
            }
            Gd.Engine.StandInMainLoop = null;
            Refused("ebuild");

            // A game runs that has them: the call starts the game's worker, and the view waits
            var tree = new Gd.SceneTree();
            var runner = new Runner { Name = "Purr" };
            runner.Has.Add("Chunk_Build");
            runner.Has.Add("Chunk_First");
            tree.Root.AddChild(runner);
            Gd.Engine.StandInMainLoop = tree;
            var chunk = Chunk(2, 3);
            chunk._PurrDispatchViews(false);
            Check(runner.Started.Count == 1 && runner.Started[0].Worker == "Chunk_Build" && runner.Started[0].Priority == 0, "the view's call didn't start the game's worker");
            if (runner.Started.Count == 1)
            {
                var plan = runner.Started[0].Values.Count == 1 ? runner.Started[0].Values[0].Obj as Gd.Collections.Dictionary : null;
                Check(plan != null && plan["seed"].AsInt32() == 3 && plan["heights"].Obj is float[] heights && heights.Length == 2
                      && plan["scale"].Obj == null && plan["name"].AsString() == "rock",
                    "a struct is given as its fields: a number, a list as a packed array, nothing for a null `float?`, text");
            }
            chunk._PurrDispatchViews(false);
            chunk._PurrDispatchViews(false);
            Check(Int(chunk, "runs") == 1 && runner.Started.Count == 1, $"a view that waits is called again: runs {Int(chunk, "runs")}");
            runner.Done(0, 2, BuiltOf(20, 2));
            Check(runner.Started.Count == 2 && runner.Started[1].Worker == "Chunk_First" && runner.Started[1].Priority == 2
                  && runner.Started[1].Values[0].Obj is int[] && runner.Started[1].Values[1].AsInt32() == 4,
                "the view didn't go on to its second worker with the first's result");
            Check(runner.Moved.Count == 1 && runner.Moved[0] == (runner.Started[1].Work, 1), "`.With(WorkerPriority.Urgent)` didn't reach the runner");
            Check(Int(chunk, "built") == 0, "the view went on before its worker was done");
            runner.Done(1, 2, Maybe(5, true));
            Check(Int(chunk, "built") == 27, $"the view's results: built {Int(chunk, "built")} (20 + 2 points + 5)");
            Check(runner.Ended.Count == 0, "work that was done was ended again");
            chunk._PurrDispatchViews(false);
            Check(Int(chunk, "runs") == 2, "a view that is done is called again");

            // A `T?` that isn't there, and values the game refuses: the task fails, and the view is called again
            runner.Started.Clear();
            var none = Chunk(3, 1);
            none._PurrDispatchViews(false);
            runner.Done(0, 2, BuiltOf(1, 0));
            runner.Done(1, 2, Maybe(0, false));
            Check(Int(none, "built") == 101, $"a result that isn't there is null: built {Int(none, "built")}");
            runner.Started.Clear();
            var refused = Chunk(4, 1);
            refused._PurrDispatchViews(false);
            runner.Done(0, 3, default);
            refused._PurrDispatchViews(false);
            Check(Int(refused, "built") == 0 && Int(refused, "runs") == 2 && runner.Started.Count == 2, "a view whose worker was refused isn't called again");

            // The node shows another entity while its view waits: the work is ended, and the view runs for the new one
            runner.Started.Clear();
            runner.Ended.Clear();
            var moved = Chunk(5, 1);
            moved._PurrDispatchViews(false);
            moved._PurrSetEntity(6L, 1L, true, 1L, true);
            moved._PurrDispatchViews(false);
            Check(runner.Ended.SequenceEqual(new[] { runner.Started[0].Work }) && runner.Started.Count == 2 && Int(moved, "runs") == 2,
                "a view that waited for another entity's worker wasn't abandoned and run again");
            runner.Done(0, 2, BuiltOf(9, 0));
            Check(runner.Started.Count == 2 && Int(moved, "built") == 0, "the abandoned call's result went on");
            // ...and a node freed while it waits never goes on
            moved.Free();
            runner.Done(1, 2, BuiltOf(9, 0));
            Check(Int(moved, "built") == 0 && runner.Started.Count == 2, "a freed node's view went on");

            // A static view for each node: one task a node, dropped with the node's entity
            runner.Started.Clear();
            runner.Ended.Clear();
            int shown = Static("shown"), runs = Static("runs");
            var each = Chunk(7, 8);
            chunkType.GetField("built").SetValue(each, 1); // Its own view has nothing to do
            each._PurrDispatchViews(false);
            each._PurrDispatchViews(false);
            Check(Static("runs") == runs + 1 && runner.Started.Count == 1, "a static view that waits is called again for the same node");
            each._PurrSetEntity(8L, 1L, true, 1L, true);
            each._PurrDispatchViews(false);
            Check(Static("runs") == runs + 2 && runner.Ended.Count == 1 && runner.Started.Count == 2, "a static view kept the task of an entity its node no longer shows");
            runner.Done(1, 2, Maybe(4, true));
            Check(Static("shown") == shown + 4, "a static view didn't go on with its worker's result");

            // Any node's own code: awaited, cancelled, and with a game that hasn't the worker
            runner.Started.Clear();
            runner.Ended.Clear();
            var menu = (Gd.Node)Activator.CreateInstance(menuType);
            menuType.GetMethod("Click").Invoke(menu, null);
            Check(Int(menu, "got") == -2 && runner.Started.Count == 1, "plain C#'s call didn't start the game's worker");
            runner.Done(0, 2, Maybe(0, true));
            Check(Int(menu, "got") == 0, "plain C# didn't go on with the result");
            menuType.GetMethod("Keep").Invoke(menu, null);
            menuType.GetField("got").SetValue(menu, -2);
            ((GApi.PurrTask<int?>)menuType.GetField("kept").GetValue(menu)).Cancel();
            Check(runner.Ended.SequenceEqual(new[] { runner.Started[1].Work }), "Cancel() didn't end the game's work");
            runner.Done(1, 2, Maybe(0, true));
            Check(Int(menu, "got") == -2, "what awaited a cancelled task went on");
            runner.Has.Clear();
            runner.Started.Clear();
            Refused("ebuild");
            runner.Running = false;
            runner.Has.Add("Chunk_First");
            Refused("ebuild");
            runner.Running = true;
            runner.Refuses = true;
            Refused("the error Godot printed before this one says why"); // The runner's, which has the embed's reason
        }
        catch (Exception e)
        {
            problems.Add("threw: " + (e is TargetInvocationException inner ? inner.InnerException : e));
        }
        finally
        {
            Gd.Engine.StandInMainLoop = before;
        }
        return problems;
    }
}
