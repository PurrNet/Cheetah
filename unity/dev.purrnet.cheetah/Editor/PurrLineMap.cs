using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace PurrNet.Cheetah.Editor
{
    // Where the lines of an assembly's lowered Purr came from, as the lowering wrote it beside the Purr
    // (<assembly>.purr.map, a line each: the Purr line, the C# file, its line and its column), read once. purrc reads the
    // map itself for everything it says (compiler/src/lines_map.c). This is for what a build that is running says, a
    // Debug.Log's line: an edit that only moved the C#'s lines builds nothing, so the build says the Purr's line, and
    // where that is in the C# is the map's as it is now (PurrBuild.SourceOf).
    sealed class PurrLineMap
    {
        int[] at, line, column;
        string[] path;

        // The map in `file`, or null where there is none
        public static PurrLineMap Read(string file)
        {
            if (!File.Exists(file)) return null;
            var entries = new List<(int at, string path, int line, int column)>();
            foreach (var entry in File.ReadAllLines(file))
            {
                var parts = entry.Split('\t');
                if (parts.Length != 4 || !int.TryParse(parts[0], out var purrLine)) continue;
                int.TryParse(parts[2], out var fromLine);
                int.TryParse(parts[3], out var fromColumn);
                entries.Add((purrLine, parts[1], fromLine, fromColumn));
            }
            // By Purr line, and those of one line in the file's order (OrderBy keeps it)
            var sorted = entries.OrderBy(e => e.at).ToArray();
            return new PurrLineMap
            {
                at = sorted.Select(e => e.at).ToArray(),
                path = sorted.Select(e => e.path).ToArray(),
                line = sorted.Select(e => e.line).ToArray(),
                column = sorted.Select(e => e.column).ToArray(),
            };
        }

        // The C# a line of the Purr came from: its own entry (the last, of several), or the nearest before it. None
        // where that entry has no file, the map's mark of where the game's own code ends: what follows, the
        // declarations the lowering writes itself (a helper of Unity's, `UnityFindNamedFar`), no C# wrote, and the
        // entry before it is another declaration's
        public bool Find(int purrLine, out string from, out int fromLine, out int fromColumn)
        {
            from = null;
            fromLine = fromColumn = 0;
            int low = 0, high = at.Length; // The first entry past the line
            while (low < high)
            {
                var middle = (low + high) / 2;
                if (at[middle] <= purrLine) low = middle + 1;
                else high = middle;
            }
            if (low == 0 || path[low - 1].Length == 0) return false;
            from = path[low - 1];
            fromLine = line[low - 1];
            fromColumn = column[low - 1];
            return true;
        }
    }
}
