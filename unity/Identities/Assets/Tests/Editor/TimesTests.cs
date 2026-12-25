// What Copy build times puts on the clipboard: how long the last compiles, script reloads and builds took.

using System;
using System.Collections;
using System.IO;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.Compilation;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    public class TimesTests
    {
        static string Event(string name, string detail, int microseconds) =>
            $"{{\"pid\":12345,\"tid\":8,\"ts\":1798059802721831,\"dur\":{microseconds},\"ph\":\"X\",\"name\":\"{name}\",\"args\":{{\"detail\":\"{detail}\"}}}}";

        [Test]
        public void ACompileIsSaidByAssemblyAndNamesNoneOfTheProjects()
        {
            var profile = "{\"traceEvents\":[" + string.Join(",\n",
                Event("Csc", "Library/Bee/artifacts/1900b0aEDbg.dag/Assembly-CSharp.dll (+2 others)", 1078544),
                Event("ComputeFileSignatureSha1", "Library\\\\Bee\\\\artifacts\\\\1900b0aEDbg.dag\\\\Assembly-CSharp.dll", 239958),
                "{\"pid\":65632,\"tid\":1,\"ts\":1,\"dur\":56609,\"ph\":\"X\",\"name\":\"<Add>b__0\",\"args\":{}}",
                Event("Csc", "Library/Bee/artifacts/1900b0aEDbg.dag/Secret.Game.dll (+2 others)", 300000),
                Event("Csc", "Library/Bee/artifacts/1900b0aEDbg.dag/Other.Secret.dll (+2 others)", 200000),
                Event("ILPostProcess", "Library/Bee/artifacts/1900b0aEDbg.dag/post-processed/Assembly-CSharp.dll (+pdb)", 362425)) + "]}";
            Assert.AreEqual("C# Assembly-CSharp 1079 ms, C# others x2 500 ms, post-process Assembly-CSharp 362 ms", PurrTimes.Steps(profile));
        }

        [Test]
        public void TheLastFiftyAreKeptInTheOrderTheyStarted()
        {
            var record = PurrTimes.Record;
            PurrTimes.Record = Path.Combine(Path.GetTempPath(), Guid.NewGuid().ToString("N"), "times.tsv");
            try
            {
                var at = new DateTime(2026, 12, 24, 12, 0, 0, DateTimeKind.Utc).Ticks;
                for (var i = 0; i < 60; i++) PurrTimes.Add(at + i * TimeSpan.TicksPerMinute, at + i * TimeSpan.TicksPerMinute + 12500000, "Script reload", "");
                PurrTimes.Add(at + 58 * TimeSpan.TicksPerMinute - 1, at + 59 * TimeSpan.TicksPerMinute, "Unity compile", "errors");
                var rows = File.ReadAllLines(PurrTimes.Record);
                Assert.AreEqual(50, rows.Length);
                CollectionAssert.AreEqual(rows.OrderBy(r => r, StringComparer.Ordinal), rows);
                StringAssert.EndsWith("\t60.00 s\tUnity compile\terrors", rows[47], "written last, and in its place");
                StringAssert.EndsWith("\t1.25 s\tScript reload\t", rows[49]);
                StringAssert.Contains(rows[49], PurrTimes.Text());
            }
            finally
            {
                Directory.Delete(Path.GetDirectoryName(PurrTimes.Record), true);
                PurrTimes.Record = record;
            }
        }

        // The project was compiled, loaded and built before its tests ran
        [Test]
        public void TheEditorsOwnWaitsAreThereAndNoPathIs()
        {
            PurrBuild.Now();
            var text = PurrTimes.Text();
            StringAssert.Contains("\tCheetah build\t", text);
            StringAssert.Contains(UnityEngine.Application.unityVersion, text);
            StringAssert.DoesNotContain(PurrSettings.ProjectFolder, text);
            StringAssert.DoesNotContain("Identities", text, "the project's assemblies aren't named");
            StringAssert.DoesNotContain("/", text.Substring(text.IndexOf("started\t", StringComparison.Ordinal)), "nor a file");
        }

        const string BeganKey = "Identities.TimesTests.Began";

        static bool Said(string what) => File.Exists(PurrTimes.Record) && File.ReadAllLines(PurrTimes.Record)
            .Any(row => string.CompareOrdinal(row, SessionState.GetString(BeganKey, "")) >= 0 && row.Contains($"\t{what}\t"));

        // Written after the reload, the compile's by a thread of its own: it's waited for
        [UnityTest]
        public IEnumerator ACompileAndTheReloadAfterItAreEachSaid()
        {
            SessionState.SetString(BeganKey, DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss.f"));
            CompilationPipeline.RequestScriptCompilation(RequestScriptCompilationOptions.CleanBuildCache); // So that C# is compiled
            yield return new WaitForDomainReload();
            for (var until = EditorApplication.timeSinceStartup + 10; EditorApplication.timeSinceStartup < until && !Said("Unity compile");) yield return null;
            Assert.IsTrue(Said("Unity compile"), "the compile's row");
            Assert.IsTrue(Said("Script reload"), "the reload's row");
            var compile = File.ReadAllLines(PurrTimes.Record).Last(row => row.Contains("\tUnity compile\t"));
            StringAssert.Contains("C# ", compile, "Unity's profile of the compile was read");
        }
    }
}
