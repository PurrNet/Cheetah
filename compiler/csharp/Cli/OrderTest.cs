// The order a project's files are read in (Lowering/Lowerer.Order.cs), checked with no file on disk: what each path
// is from the project's folder, on Windows' spelling and on a Unix one, and the order of a project's files whatever
// order they are handed in. And that a game whose types are written in several files is one text then.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using PurrNet.Cheetah.CSharp;

static class OrderTest
{
    // A project's files in the order they are read, each with why it is where it is
    static readonly string[] Ordered =
    {
        "../Shared/Util.cs",        // A package beside the project: `.` is before every letter
        "Assets/effects/Glow.cs",   // `effects` before `Enemies`: f is before n, and the case of the E decides nothing
        "Assets/Enemies/Orc.cs",
        "Assets/Unit/Stats.cs",     // The folder `Unit` is the start of the name `Unit.cs`
        "Assets/Unit.cs",           // `.` is before `s`
        "Assets/Units/Archer.cs",
        "Assets/Zeta.cs",           // The same but for case: by the characters' codes, Z before z
        "Assets/zeta.cs",
        "Packages/Game/Rules.cs",
    };

    // A game whose types are in more than one file, by the files' paths. `\\` is after every capital letter and `/` before
    // them all: whole paths have `Effects/Burn.cs` after `EffectsBase.cs` on Windows, and before it on a Unix
    static readonly Dictionary<string, string> Parted = new Dictionary<string, string>
    {
        ["Assets/Game.cs"] = "[assembly: Settings(title = \"Parts\", tickRate = 30, maxPlayers = 1)] public struct Main : IScene { } "
            + "public static class Rules { [On<Events.EarlySpawned>, With<Main>] static void Setup(Events.EarlySpawned spawned) { Spawn(new Runner()); } }",
        ["Assets/Runner.cs"] = "public class Runner : SimulatedIdentity { public Purse purse; [NonSerialized] public Effect effect; public int left; "
            + "[Simulate] void Run() { purse = new Purse(3); purse.Pay(); purse.Keep(); effect = tick > 1 ? new Burn(2) : new Chill(); left = effect.Do() + purse.Worth; } }",
        ["Assets/Unit/Purse.cs"] = "public partial struct Purse { public int gold; public Purse(int gold) { this.gold = gold; kept = 0; } public void Pay() { gold--; Count(); } }",
        ["Assets/UnitExtras.cs"] = "public partial struct Purse { public int kept; public int Worth => gold + kept; public void Keep() { kept++; } void Count() { kept += 2; } }",
        ["Assets/Effects/Burn.cs"] = "public partial class Burn : Effect { public int heat; public Burn(int heat) { this.heat = heat; } public override int Do() => heat + power + more; }",
        ["Assets/EffectsBase.cs"] = "public abstract partial class Effect { public int power; public abstract int Do(); } public partial class Burn { public int more; } "
            + "public class Chill : Effect { public int cold; public override int Do() => cold + time; }",
        ["Assets/Zeta.cs"] = "public abstract partial class Effect { public int time; }",
    };

    public static List<string> Problems(IEnumerable<MetadataReference> references)
    {
        var problems = new List<string>();
        void same(string what, string got, string expected)
        {
            if (got != expected)
                problems.Add($"{what}: `{got}`, expected `{expected}`");
        }

        same("a file in the project, Windows", Lowerer.PathFrom("C:/Game/", "C:\\Game\\Assets\\Scripts\\Lobby.cs"), "Assets/Scripts/Lobby.cs");
        same("a folder spelled in another case", Lowerer.PathFrom("c:/game", "C:/Game/Assets/Lobby.cs"), "Assets/Lobby.cs");
        same("a file in the project, Unix", Lowerer.PathFrom("/home/me/Game/", "/home/me/Game/Assets/Lobby.cs"), "Assets/Lobby.cs");
        same("a file beside the project", Lowerer.PathFrom("/home/me/Game", "/home/me/Shared/Util.cs"), "../Shared/Util.cs");
        same("a file on another drive", Lowerer.PathFrom("C:/Game", "D:\\Shared\\Util.cs"), "D:/Shared/Util.cs");
        same("a file with no folder of its own", Lowerer.PathFrom("C:/Game", "Generated\\Commands.g.cs"), "Generated/Commands.g.cs");
        same("no project", Lowerer.PathFrom(null, "C:\\Game\\A.cs"), "C:/Game/A.cs");

        // The same project on Windows and on a Unix, its files handed over in three orders
        foreach (var root in new[] { "C:\\Work\\Game", "/home/me/Game" })
        {
            char slash = root[0] == '/' ? '/' : '\\';
            string whole(string path) => (path.StartsWith("../", StringComparison.Ordinal)
                ? root.Substring(0, root.LastIndexOf(slash)) + slash + path.Substring(3)
                : root + slash + path).Replace('/', slash);
            var orders = new[]
            {
                Ordered.Reverse().ToArray(),
                Ordered.OrderBy(path => path, StringComparer.Ordinal).ToArray(),
                Ordered.Skip(4).Concat(Ordered.Take(4)).ToArray(),
            };
            foreach (var order in orders)
            {
                var trees = order.Select(path => CSharpSyntaxTree.ParseText("", path: whole(path))).ToList();
                var got = Lowerer.InOrder(trees, root).Select(tree => Lowerer.PathFrom(root, tree.FilePath)).ToArray();
                if (!got.SequenceEqual(Ordered))
                    problems.Add($"the files of {root}, handed over as {string.Join(", ", order)}, are read as {string.Join(", ", got)}");
            }
        }
        string written = null;
        foreach (var root in new[] { "C:\\Work\\Game", "/home/me/Game" })
        {
            foreach (var order in new[] { Parted.Keys.ToList(), Parted.Keys.Reverse().ToList(), Parted.Keys.OrderBy(path => path, StringComparer.Ordinal).ToList() })
            {
                var trees = order.Select(path => CSharpSyntaxTree.ParseText("using System; using PurrNet.Cheetah; using static PurrNet.Cheetah.Match; " + Parted[path],
                    path: root[0] == '/' ? root + "/" + path : root + "\\" + path.Replace('/', '\\')));
                var lowered = Lowerer.Lower(CSharpCompilation.Create("Game", trees, references, new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary)), root);
                foreach (var said in lowered.Diagnostics)
                    problems.Add($"a game with types in several files: {said.Id} {said.Message}");
                if (lowered.HasCSharpError || lowered.Purr.Length == 0)
                    problems.Add("a game with types in several files doesn't compile");
                else if (lowered.Purr != (written ??= lowered.Purr))
                    problems.Add($"a game with types in several files is another one in {root}, handed over as {string.Join(", ", order)}:\n{lowered.Purr}\nand first\n{written}");
            }
        }
        return problems;
    }
}
