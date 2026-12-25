// purr-cs --lowering-times <file.rsp> [--rounds <n>] [--edit <file.cs>] [--with <folder>] [-o <folder>]: where the time of a big assembly's
// lowering goes, step by step. The response file is one Unity left for its compiler (Library/Bee/artifacts/.../<assembly>.rsp),
// and each round compiles as Unity's compile does up to C#'s own code: the files read anew, the generator run on them
// and what it began taken to its end as the analyzer takes it. With --edit, each round has another line in that file;
// with --with, the C# other generators wrote is compiled too; with -o, what the last round wrote is left there, to
// compare with another build's. Unity's compile server has the garbage collector of a server: DOTNET_gcServer=1 gives
// this one it. The first rounds are the compiler warming up: the figures are the middle one's of the rest.

using System;
using System.Collections.Generic;
using System.Collections.Immutable;
using System.Diagnostics;
using System.IO;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.Text;
using PurrNet.Cheetah.CSharp;

static partial class Program
{
    static int LoweringTimes(string[] args)
    {
        string rsp = args[0], edited = null, with = null, into = null;
        int rounds = 8;
        for (int i = 1; i + 1 < args.Length; i += 2)
        {
            if (args[i] == "--rounds") rounds = Math.Max(3, int.Parse(args[i + 1]));
            else if (args[i] == "--edit") edited = Path.GetFullPath(args[i + 1]);
            else if (args[i] == "--with") with = args[i + 1];
            else if (args[i] == "-o") into = args[i + 1];
            else
            {
                Console.Error.WriteLine($"purr-cs: --lowering-times has no `{args[i]}`: it takes --rounds <n>, --edit <file.cs>, --with <folder> and -o <folder>");
                return 2;
            }
        }
        // The project's folder is where Unity's compiler runs: the paths in the file are from it
        var project = Directory.GetCurrentDirectory();
        var asked = CSharpCommandLineParser.Default.Parse(new[] { "@" + Path.GetFullPath(rsp) }, project, null);
        var paths = asked.SourceFiles.Select(f => f.Path).ToList();
        if (with != null)
            paths.AddRange(Directory.GetFiles(with, "*.cs", SearchOption.AllDirectories).Where(f => !f.Replace('\\', '/').Contains("PurrNet.Cheetah.CSharp.Generator/")));
        var references = asked.MetadataReferences.Select(r => (MetadataReference)MetadataReference.CreateFromFile(Path.GetFullPath(r.Reference, project))).ToList();
        var texts = paths.AsParallel().AsOrdered().Select(File.ReadAllText).ToList();
        var file = ImmutableArray.Create<AdditionalText>(new Handed(asked.CompilationName + ".UnityAdditionalFile.txt", project));
        var steps = new List<string>();
        var taken = new Dictionary<string, List<double>>();
        LoweringResult result = null;
        for (int round = 0; round < rounds; round++)
        {
            var trees = paths.AsParallel().AsOrdered().Select((path, i) => CSharpSyntaxTree.ParseText(SourceText.From(string.Equals(path, edited, StringComparison.OrdinalIgnoreCase)
                ? texts[i] + "\n// " + round : texts[i], System.Text.Encoding.UTF8), asked.ParseOptions, path)).ToList();
            Compilation compilation = CSharpCompilation.Create(asked.CompilationName, trees, references, asked.CompilationOptions);
            GC.Collect();
            var paused = GC.GetTotalPauseDuration();
            var clock = Stopwatch.StartNew();
            double last = 0;
            void did(string step, double ms)
            {
                lock (taken)
                {
                    if (!taken.TryGetValue(step, out var of))
                    {
                        taken[step] = of = new List<double>();
                        steps.Add(step);
                    }
                    while (of.Count < round) of.Add(0);
                    if (of.Count == round) of.Add(0);
                    of[round] += ms;
                }
            }
            Lowerer.Did = step =>
            {
                double at = clock.Elapsed.TotalMilliseconds;
                did("  " + step, at - last);
                last = at;
            };
            CSharpGeneratorDriver.Create(new[] { new Generator().AsSourceGenerator() }, file, asked.ParseOptions).RunGeneratorsAndUpdateCompilation(compilation, out var game, out _);
            did("the generator", clock.Elapsed.TotalMilliseconds);
            var simulated = GameCode.SimulatedTrees(game, default);
            var begun = simulated == null ? null : BegunLowering.Of(game, simulated);
            if (begun == null)
            {
                Console.Error.WriteLine("purr-cs: this assembly has no simulated code");
                return 1;
            }
            result = begun.Result(default);
            did("the lowering's end", clock.Elapsed.TotalMilliseconds);
            did("...of it, the garbage collector's", (GC.GetTotalPauseDuration() - paused).TotalMilliseconds);
            Lowerer.Did = null;
        }
        if (result == null)
        {
            Console.Error.WriteLine("purr-cs: the simulated code has C# errors (another generator's files go in --with)");
            return 1;
        }
        foreach (var step in steps)
        {
            var warm = taken[step].Skip(2).OrderBy(ms => ms).ToList();
            Console.WriteLine($"{warm[warm.Count / 2],8:0} ms  {step}  (first {taken[step][0]:0})");
        }
        foreach (var d in result.Diagnostics.Where(d => !d.IsHint).Take(5))
            Console.WriteLine(d);
        if (into != null)
        {
            Directory.CreateDirectory(into);
            File.WriteAllText(Path.Combine(into, asked.CompilationName + ".purr"), result.Purr);
            File.WriteAllText(Path.Combine(into, asked.CompilationName + ".identities.json"), result.Identities() ?? "");
            File.WriteAllText(Path.Combine(into, asked.CompilationName + ".said"), string.Join("\n", result.Diagnostics) + "\n" + result.ThreadHints()
                + string.Join("\n", result.Sources.OrderBy(s => s.Key).Select(s => s.Key + " " + s.Value?.GetLineSpan())));
        }
        return 0;
    }
}
