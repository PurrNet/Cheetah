// The order a project's files are read in (Lowering/Lowerer.Order.cs), checked with no file on disk: what each path
// is from the project's folder, on Windows' spelling and on a Unix one, and the order of a project's files whatever
// order they are handed in.

using System;
using System.Collections.Generic;
using System.Linq;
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

    public static List<string> Problems()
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
        return problems;
    }
}
