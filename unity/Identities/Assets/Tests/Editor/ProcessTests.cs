// The programs the editor runs (PurrProcesses): one's output ends with it, whatever was started in the same moment. A
// program that ran as long as a match, `purr edits`, was handed the pipes of a `purr register` started beside it, and
// the match's first Consensus room waited 30 seconds for that one's last word and never opened.

using System.Diagnostics;
using System.Threading;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;

namespace Identities.EditorTests
{
    public class ProcessTests
    {
        static Process Purr(string words) => new Process
        {
            StartInfo = new ProcessStartInfo
            {
                FileName = PurrSettings.Find(out _), Arguments = words, WorkingDirectory = PurrSettings.ProjectFolder, UseShellExecute = false,
                CreateNoWindow = true, RedirectStandardInput = true, RedirectStandardOutput = true, RedirectStandardError = true,
            }
        };

        [Test]
        public void AProgramsOutputEndsWithItWhileOneStartedBesideItRuns()
        {
            for (var i = 0; i < 20; i++)
            {
                using var stays = Purr("unity --kinds"); // It reads names until its input ends
                using var ends = Purr("--version");
                using var both = new Barrier(2);
                var beside = new Thread(() =>
                {
                    both.SignalAndWait();
                    PurrProcesses.Begin(stays);
                });
                beside.Start();
                both.SignalAndWait();
                PurrProcesses.Begin(ends);
                var said = ends.StandardOutput.ReadToEndAsync();
                var ended = said.Wait(5000);
                beside.Join();
                Assert.IsFalse(stays.HasExited, "the one beside it still runs");
                stays.StandardInput.Close(); // Ends it, and with it a wait it caused
                Assert.IsTrue(ended, $"start {i}: the end of purr --version's output isn't heard while a program started beside it runs");
                StringAssert.StartsWith("purr ", said.Result);
                Assert.IsTrue(stays.WaitForExit(10000));
            }
        }
    }
}
