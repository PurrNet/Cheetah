// Which assemblies hold game code (GameCode.Has, which Unity's compile asks before it lowers one, and writes
// <assembly>.none of one that holds none): `[assembly: Settings(...)]` alone does, as a Unity project whose game is
// its scenes has it (unity/Physics2D before its Kicker2D); plain C# with an attribute of .NET's on its assembly
// doesn't; a component does.

using System.Collections.Generic;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using PurrNet.Cheetah.CSharp;

static partial class Program
{
    static List<string> GameCodeProblems()
    {
        var problems = new List<string>();
        bool Has(string source) => GameCode.Has(CSharpCompilation.Create("Game", new[] { CSharpSyntaxTree.ParseText(source) }, References(),
            new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary)), CancellationToken.None);
        if (!Has("using PurrNet.Cheetah;\n[assembly: Settings(title = \"Yard\", maxPlayers = 1)]\n"))
            problems.Add("an assembly whose only C# is [assembly: Settings(...)] holds no game code: Unity's compile would write none of its settings");
        if (Has("[assembly: System.Reflection.AssemblyTitle(\"Plain\")]\npublic class Plain { public int x; }\n"))
            problems.Add("an assembly of plain C#, with an attribute of .NET's on it, holds game code");
        if (!Has("using PurrNet.Cheetah;\npublic struct Score : IComponent { public int points; }\n"))
            problems.Add("an assembly with a component holds no game code");
        if (!Has("using PurrNet.Cheetah;\npublic class Hud { void OnEnable() => PurrEvents.Subscribe<Events.PlayerJoined>(OnJoin); void OnJoin() { } }\n"))
            problems.Add("a plain-C# assembly calling PurrEvents.Subscribe<T> holds no game code: its [Embed] event taps wouldn't be emitted");
        if (!Has("using PurrNet.Cheetah;\npublic class Tracker { public SimulatedIdentity id; void OnEnable() => id.Subscribe<Events.Spawned>(OnSpawn); void OnSpawn() { } }\n"))
            problems.Add("a plain-C# assembly calling SimulatedIdentity.Subscribe<T> holds no game code: its [Embed] event taps wouldn't be emitted");
        if (Has("public class Other { public void Subscribe<T>(System.Action a) { } void Run() => Subscribe<int>(() => { }); }\n"))
            problems.Add("an unrelated Subscribe<T> in plain C# with no PurrNet.Cheetah reference holds game code");
        return problems;
    }
}
