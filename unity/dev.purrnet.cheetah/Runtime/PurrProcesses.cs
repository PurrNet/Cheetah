#if UNITY_EDITOR
using System.Diagnostics;

namespace PurrNet.Cheetah.Unity
{
    // Where every program the editor's part of the package runs is started. Windows hands a new program each handle that
    // may be inherited at that moment, and Unity's Process.Start, unlike .NET's own, takes no turns: one started while
    // another's pipes are being made gets those too, and as long as it runs, nobody hears that other one's output end.
    // `purr edits`, which runs as long as a match, held `purr register`'s so, and the match's first room never opened.
    internal static class PurrProcesses
    {
        static readonly object turn = new object();

        internal static void Begin(Process process)
        {
            lock (turn) process.Start();
        }

        internal static Process Begin(ProcessStartInfo start)
        {
            var process = new Process { StartInfo = start };
            Begin(process);
            return process;
        }
    }
}
#endif
