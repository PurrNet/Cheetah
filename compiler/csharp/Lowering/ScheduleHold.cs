// What the game's last build says of each system's threads, as an IDE's analysis is handed it: the package writes it a
// file of a line a system, `Link_Drift<TAB>on one thread: it changes Transform, ...` (Editor/PurrIde.cs, of the schedule
// purrc writes beside each build). A hint only the whole game decides ("asks") is said of the code as it is typed, which
// no build knows yet, where that build kept one of its methods on one thread for the hint's own reason. Of a game that
// is built purrc holds the hints itself (compiler/src/schedule_text.c, hold_hints). After
// the systems come the uses of a reference nothing tested, which that build found (UntestedUses).

using System;
using System.Collections.Generic;
using System.Linq;

namespace PurrNet.Cheetah.CSharp
{
    public sealed class ScheduleHold
    {
        readonly Dictionary<string, string> threads = new Dictionary<string, string>(StringComparer.Ordinal);

        public UntestedUses Untested { get; private set; }

        public static ScheduleHold Read(string text)
        {
            var read = new ScheduleHold();
            var lines = text.Split('\n');
            read.Untested = UntestedUses.Read(lines);
            foreach (var line in lines)
            {
                if (line.StartsWith(UntestedUses.Start, StringComparison.Ordinal))
                    continue;
                int tab = line.IndexOf('\t');
                if (tab > 0) read.threads[line.Substring(0, tab)] = line.Substring(tab + 1).TrimEnd('\r');
            }
            return read;
        }

        // How many systems the file has: none before the project's first build
        public int Systems => threads.Count;

        public bool Holds(LoweringDiagnostic hint) =>
            hint.OneThread.Any(method => threads.TryGetValue(method, out var said) && said.StartsWith("on one thread: " + hint.Asks, StringComparison.Ordinal));
    }
}
