// What callers hold for the methods they call (Lowering/Lowerer.Identity.Facts.Settling.cs). A method learned as the code is
// written is settled with those it changes alone, so each test's game is lowered a second time with every method settled
// again each time, and the two have to be the same. And a game of a long chain of calls lowers at all.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using PurrNet.Cheetah.CSharp;

static partial class Program
{
    // What differs of a game lowered with every method settled again, or null
    static string SettledLikeWhole(LoweringResult result, Func<LoweringResult> lower)
    {
        const string settled = "the lowering that settles what changed alone (Facts.Settling)";
        Lowerer.SettlesAll = true;
        try
        {
            var whole = lower();
            string said(LoweringResult of) => string.Join("\n", of.Diagnostics);
            return Differs("what is said", said(whole), said(result), settled) ?? Differs("the Purr", whole.Purr, result.Purr, settled)
                ?? Differs("the facts", whole.Identities() ?? "", result.Identities() ?? "", settled) ?? Differs("the hints", whole.ThreadHints(), result.ThreadHints(), settled);
        }
        finally
        {
            Lowerer.SettlesAll = false;
        }
    }

    const int ChainLong = 1500;

    // A chain of methods, each calling the next, on a stack of half a megabyte: what one call of the lowering's a method takes
    // wouldn't fit. The last reaches what every one before it needs then, and makes a struct whose constructor is learned late
    static List<string> SettlingProblems(IEnumerable<MetadataReference> references)
    {
        var source = new StringBuilder("using PurrNet.Cheetah;\nusing UnityEngine;\npublic partial class Chain : SimulatedIdentity\n{\n    public int hp;\n    [Simulate] void Step() => M0();\n");
        for (int i = 0; i < ChainLong; i++)
            source.Append($"    void M{i}() {{ hp++; M{i + 1}(); }}\n");
        source.Append($"    void M{ChainLong}() {{ transform.position += new Push(2).By() * Match.deltaTime; }}\n}}\n"
            + "public struct Push\n{\n    public float size;\n    public Push(float by) { size = by * 2; }\n    public Vector3 By() => Vector3.up * size;\n}\n");
        var problems = new List<string>();
        var game = CSharpCompilation.Create("Chain", new[] { CSharpSyntaxTree.ParseText(source.ToString(), path: "Chain.cs") },
            references, new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
        LoweringResult result = null;
        var thread = new Thread(() => result = Lowerer.Lower(game), 512 * 1024);
        thread.Start();
        thread.Join();
        problems.AddRange(result.Diagnostics.Where(d => !d.IsHint).Select(d => d.Message));
        // The first is handed what the last reaches
        const string first = "void Chain_M0() given (mut Transform transform, mut Chain chain)";
        if (problems.Count == 0 && !result.Purr.Contains(first))
            problems.Add("The chain's first method isn't `" + first + "`:\n" + string.Join("\n", result.Purr.Split('\n').Where(line => line.Contains("_M0("))));
        if (SettledLikeWhole(result, () => Lowerer.Lower(game)) is string other)
            problems.Add(other);
        return problems;
    }
}
