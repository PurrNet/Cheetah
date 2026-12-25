// The order the game's files are read in. Declarations are written in the order they are read, and the methods the
// simulation runs that touch the same things run in the order they are written: so the order of the files is part of
// what the game means, and it is the project's, never the order a compile was handed its files in.
//
// The rule: files by their path from the project's folder (`Assets/Scripts/Lobby.cs`), then a file's methods as
// written. Two paths are compared folder by folder, each name a character at a time by its UTF-16 code with `A` to
// `Z` taken as `a` to `z`; a name that is the start of another comes first; two paths that differ in nothing but
// that case are in the order of the codes themselves. Nothing of the machine's language, its file system or its
// .NET takes part, so Windows, macOS and Linux give one order.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Microsoft.CodeAnalysis;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The compilation's files, in the order above
        readonly List<SyntaxTree> trees;

        public static List<SyntaxTree> InOrder(IEnumerable<SyntaxTree> files, string root)
        {
            var keyed = files.Select((tree, at) => new KeyValuePair<string, KeyValuePair<int, SyntaxTree>>(PathFrom(root, tree.FilePath), new KeyValuePair<int, SyntaxTree>(at, tree))).ToList();
            // Files of one path (what a generator wrote under one name) stay in the order they came in
            keyed.Sort((a, b) =>
            {
                int order = ComparePaths(a.Key, b.Key);
                return order != 0 ? order : a.Value.Key.CompareTo(b.Value.Key);
            });
            return keyed.Select(k => k.Value.Value).ToList();
        }

        // A file's path from the project's folder, `/` between its folders. A file outside the folder is reached with
        // `..`, as a package beside the project is; one on another drive, or with no folder of its own to say (a file
        // a generator wrote), keeps the path it has.
        public static string PathFrom(string root, string path)
        {
            path = (path ?? "").Replace('\\', '/');
            if (string.IsNullOrEmpty(root) || !Rooted(path))
                return path;
            var from = Names(root.Replace('\\', '/'));
            var to = Names(path);
            if (from.Count > 0 && to.Count > 0 && Drive(from[0]) != Drive(to[0]))
                return path;
            int same = 0;
            while (same < from.Count && same < to.Count - 1 && SameName(from[same], to[same]))
                same++;
            return string.Join("/", Enumerable.Repeat("..", from.Count - same).Concat(to.Skip(same)));
        }

        static bool Rooted(string path) => path.StartsWith("/", StringComparison.Ordinal) || path.Length > 1 && path[1] == ':';

        static string Drive(string name) => name.EndsWith(":", StringComparison.Ordinal) ? name.ToUpperInvariant() : "";

        static List<string> Names(string path) => path.Split('/').Where(name => name.Length > 0 && name != ".").ToList();

        static char Folded(char c) => c >= 'A' && c <= 'Z' ? (char)(c + ('a' - 'A')) : c;

        static bool SameName(string a, string b) => CompareNames(a, b) == 0;

        static int CompareNames(string a, string b)
        {
            for (int i = 0; i < a.Length && i < b.Length; i++)
            {
                char x = Folded(a[i]), y = Folded(b[i]);
                if (x != y)
                    return x < y ? -1 : 1;
            }
            return a.Length.CompareTo(b.Length);
        }

        public static int ComparePaths(string a, string b)
        {
            var x = Names(a);
            var y = Names(b);
            for (int i = 0; i < x.Count && i < y.Count; i++)
            {
                int order = CompareNames(x[i], y[i]);
                if (order != 0)
                    return order;
            }
            if (x.Count != y.Count)
                return x.Count.CompareTo(y.Count);
            return string.CompareOrdinal(a, b);
        }
    }
}
