// What the game's `.purr` files use of the [Local] fields of its C# classes (PurrLocalUses, and the post-processor's
// IdentityFacts). The game's Hails.purr reads Scout.hailed and writes Scout.hailedBack, which none of the game's C#
// touches in simulated code: purr's build says so beside itself (Library/Purr/local-uses.json), the scripts are
// compiled by it (each weave's record, Library/Purr/woven/<assembly>.uses), and where a build says another thing
// than the scripts were compiled by, they are compiled again, once. What the fields then do in a running match is
// the play tests' (MatchTests.Reads).
//
// The last test goes through Unity's compile and a load of the scripts twice, as HintTests' do: what it changed is
// kept in Temp/HintTests until it is put back.

using System;
using System.Collections;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using NUnit.Framework.Interfaces;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEngine;
using UnityEngine.TestTools;
using Debug = UnityEngine.Debug;

[assembly: UnityEngine.TestRunner.TestRunCallback(typeof(Identities.EditorTests.InitialLocalUses))]

namespace Identities.EditorTests
{
    // Capture the first test domain before any fixture can edit a script and repair a stale cold weave.
    // Keep the result through test-driven domain reloads and report it only in the local-use test.
    public class InitialLocalUses : UnityEngine.TestRunner.ITestRunCallback
    {
        const string Key = "Identities.Tests.InitialLocalUses";
        public static string Record => SessionState.GetString(Key, "");

        public void RunStarted(ITest testsToRun)
        {
            if (Application.isBatchMode && Record.Length != 0) return;
            var path = Path.Combine(PurrSettings.ProjectFolder, "Library", "Purr", "woven", "Identities.Game.uses");
            SessionState.SetString(Key, File.Exists(path) ? File.ReadAllText(path) : "missing");
        }

        public void RunFinished(ITestResult result) { }
        public void TestStarted(ITest test) { }
        public void TestFinished(ITestResult result) { }
    }

    public class LocalUsesTests
    {
        const string HailsFile = "Assets/Game/Hails.purr";

        static string Folder => Path.Combine(PurrSettings.ProjectFolder, "Library", "Purr");
        static string Record => Path.Combine(Folder, "woven", "Identities.Game.uses");

        [OneTimeSetUp]
        public void TheGameIsBuilt()
        {
            HintTests.Built("the game builds");
        }

        [TearDown]
        public void WhatATestChangedIsPutBack()
        {
            if (!HintTests.PutBack(HailsFile)) return;
            // ...and built, so the tests after a failed one read the build of the game as it is
            Debug.Log("LocalUsesTests: put back what a test that failed had changed, and built: " + PurrBuild.Now());
        }

        static string Line(params string[] parts) => string.Join("\t", parts);

        // What is stale, each field once whatever the number of assemblies compiled by it
        static string Stale(string folder) =>
            string.Join(" ", PurrLocalUses.Check(folder).Select(one => $"{one.field}:{one.woven}>{one.now}").Distinct().OrderBy(text => text, StringComparer.Ordinal));

        [Test]
        public void TheBuildSaysWhichFilesUseEachLocalFieldAndTheScriptsWereCompiledByIt()
        {
            var initial = InitialLocalUses.Record.Split(new[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries);
            CollectionAssert.Contains(initial, Line("Identities.Scout", "hailed", "Identities.Game", "none", "read"), "before any EditMode fixture runs");
            CollectionAssert.Contains(initial, Line("Identities.Scout", "hailedBack", "Identities.Game", "none", "write"), "before any EditMode fixture runs");
            var uses = File.ReadAllText(Path.Combine(Folder, "local-uses.json"));
            // The view written as Purr, by its own file
            StringAssert.IsMatch("\"of\": \"Identities.Scout\", \"field\": \"hailed\", \"reads\": \\[\"[^\"]*Hails\\.purr\"\\], \"writes\": \\[\\]", uses);
            StringAssert.IsMatch("\"of\": \"Identities.Scout\", \"field\": \"hailedBack\", \"reads\": \\[\\], \"writes\": \\[\"[^\"]*Hails\\.purr\"\\]", uses);
            // The class's own view, by the Purr its C# was lowered to
            StringAssert.IsMatch("\"of\": \"Identities.Scout\", \"field\": \"asked\", \"reads\": \\[\"Library/Purr/csharp/Identities\\.Game\\.purr\"\\], \"writes\": \\[\\]", uses);
            Assert.IsFalse(Regex.IsMatch(uses, "\"field\": \"mine\""), "a field no code of the simulation's names is not in it");

            // Each weave left what it went by: what the lowering said of the field, and what it was taken as
            var record = File.ReadAllLines(Record);
            CollectionAssert.Contains(record, Line("Identities.Scout", "hailed", "Identities.Game", "none", "read"), "a field only a .purr view reads is read by the simulation");
            CollectionAssert.Contains(record, Line("Identities.Scout", "hailedBack", "Identities.Game", "none", "write"), "...and one it writes is written by it");
            CollectionAssert.Contains(record, Line("Identities.Scout", "asked", "Identities.Game", "read", "read"), "what the class's own C# does is as the lowering said");
            CollectionAssert.Contains(record, Line("Identities.Scout", "mine", "Identities.Game", "none", "none"), "...and plain C#'s own field is still its own");
            Assert.AreEqual("", Stale(Folder), "nothing here was compiled by another use than the build says");
        }

        [Test]
        public void OnlyStaleEditorWeavesAreInvalidated()
        {
            var root = Path.Combine(PurrSettings.ProjectFolder, "Temp", Guid.NewGuid().ToString("N"));
            string Make(string graph, string file)
            {
                var path = Path.Combine(root, graph, file);
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                File.WriteAllText(path, "fixture");
                return path;
            }
            try
            {
                var raw = Make("123E.dag", "Game.dll");
                var woven = Make("123E.dag", "post-processed/Game.dll");
                var other = Make("123E.dag", "post-processed/Other.dll");
                var player = Make("123P.dag", "post-processed/Game.dll");
                var stale = new PurrLocalUses.Stale { assembly = "Game" };
                Assert.IsTrue(PurrLocalUses.InvalidateWeaves(root, new[] { stale, stale }));
                Assert.IsFalse(File.Exists(woven));
                Assert.IsTrue(PurrLocalUses.InvalidateWeaves(root, new[] { stale }), "already invalidated by the batch build");
                Assert.IsTrue(File.Exists(raw) && File.Exists(other) && File.Exists(player));
            }
            finally
            {
                if (Directory.Exists(root)) Directory.Delete(root, true);
            }
        }

        [Test]
        public void ARecordIsHeldToWhatTheBuildSaysNow()
        {
            var folder = Path.Combine(PurrSettings.ProjectFolder, "Temp", "LocalUsesTests");
            if (Directory.Exists(folder)) Directory.Delete(folder, true);
            Directory.CreateDirectory(Path.Combine(folder, "woven"));
            Assert.AreEqual("", Stale(folder), "with no record there is nothing to hold");
            File.WriteAllLines(Path.Combine(folder, "woven", "Game.uses"), new[]
            {
                Line("N.Scout", "plain", "Game", "none", "none"),
                Line("N.Scout", "hailed", "Game", "none", "none"),    // A .purr view reads it now
                Line("N.Scout", "own", "Game", "read", "read"),       // Only the Purr its own C# was lowered to names it
                Line("N.Scout", "dropped", "Game", "none", "write"),  // A .purr view wrote it, and no longer does
                Line("N.Scout", "more", "Game", "read", "read"),      // A .purr view writes what the C# reads
                Line("N.Other", "lit", "Else", "none", "none"),       // Game's lowered C# reads a field of another assembly's class
                "not a line of it",
            });
            // With no file from a build, each field is as the lowering said: one woven by more than that is stale
            Assert.AreEqual("dropped:write>none", Stale(folder));
            var uses = Path.Combine(folder, "local-uses.json");
            File.WriteAllText(uses, (@"{'localFields': [
  {'of': 'N.Scout', 'field': 'hailed', 'reads': ['Assets/Game/Hails.purr'], 'writes': []},
  {'of': 'N.Scout', 'field': 'own', 'reads': ['Library/Purr/csharp/Game.purr'], 'writes': ['Library\\Purr\\csharp\\Game.purr']},
  {'of': 'N.Scout', 'field': 'more', 'reads': ['Library/Purr/csharp/Game.purr'], 'writes': ['Assets/Game/Hails.purr']},
  {'of': 'N.Other', 'field': 'lit', 'reads': ['Library/Purr/csharp/Game.purr'], 'writes': []},
  {'of': 'N.Nowhere', 'field': 'x', 'reads': ['Assets/Game/Hails.purr'], 'writes': []}
]}").Replace('\'', '"'));
            Assert.AreEqual("dropped:write>none hailed:none>read lit:none>read more:read>both", Stale(folder),
                "a field is stale where the files other than its class's own lowered C# make it another");
            var stale = PurrLocalUses.Check(folder);
            var hailed = PurrLocalUses.Text(stale.First(one => one.field == "hailed"));
            StringAssert.Contains("[Local] N.Scout.hailed is now read by simulated code (Assets/Game/Hails.purr)", hailed);
            StringAssert.Contains("Game was compiled when it was unused. Once compiled again, plain C# writes to it now reach the simulation", hailed);
            var dropped = PurrLocalUses.Text(stale.First(one => one.field == "dropped"));
            StringAssert.Contains("is no longer used by simulated code", dropped);
            StringAssert.Contains("plain C# now reads its own value", dropped);
            StringAssert.Contains("plain C# now reads the simulation's value", PurrLocalUses.Text(stale.First(one => one.field == "more")));
            // A file half written, by a build that is writing it, decides nothing
            File.WriteAllText(uses, "{\"localFields\": [{\"of\": \"N.Scout\"");
            Assert.AreEqual("", Stale(folder), "a file that is no JSON yet decides nothing");
            Directory.Delete(folder, true);
        }

        // A build is taken in while the game plays (PurrLive), and a compile asked for under a match would wait for
        // Play's end, load the scripts under it or end Play, by the editor's own preference: none is asked for then
        [Test]
        public void NoCompileIsAskedForUnderAMatchThatPlays()
        {
            Assert.AreEqual(PurrLocalUses.Then.Compile, PurrLocalUses.What(playing: false, batchBuilt: false), "an editor that isn't playing has the scripts compiled again at once");
            Assert.AreEqual(PurrLocalUses.Then.WhenPlayEnds, PurrLocalUses.What(playing: true, batchBuilt: false), "one that plays says it, and has them compiled when Play ends");
            Assert.AreEqual(PurrLocalUses.Then.NextEditor, PurrLocalUses.What(playing: false, batchBuilt: true), "a batch run that has built compiles nothing under its work");
            Assert.AreEqual(PurrLocalUses.Then.NextEditor, PurrLocalUses.What(playing: true, batchBuilt: true), "...playing or not");
        }

        [Test]
        public void HoldingTheRecordsCostsABuildLittle()
        {
            var took = new double[15];
            for (var i = 0; i < took.Length; i++)
            {
                var watch = Stopwatch.StartNew();
                PurrLocalUses.Check(Folder);
                took[i] = watch.Elapsed.TotalMilliseconds;
            }
            Array.Sort(took);
            // ...and what a build's end costs where the build left its file as it was, which is every build but
            // the one that changes what a `.purr` file uses: one look at the file's time
            PurrLocalUses.Ask(false);
            var left = new double[took.Length];
            for (var i = 0; i < left.Length; i++)
            {
                var watch = Stopwatch.StartNew();
                PurrLocalUses.Built();
                left[i] = watch.Elapsed.TotalMilliseconds;
            }
            Array.Sort(left);
            var records = Directory.GetFiles(Path.Combine(Folder, "woven"), "*.uses");
            Debug.Log($"[measured] holding the scripts' records to the build's local-uses.json, Unity {Application.unityVersion}, {took.Length} runs each: " +
                      $"{took[0]:0.00} to {took[took.Length - 1]:0.00} ms, middle {took[took.Length / 2]:0.00} ({records.Length} records of {records.Sum(record => File.ReadAllLines(record).Length)} fields, " +
                      $"{new FileInfo(Path.Combine(Folder, "local-uses.json")).Length} bytes of local-uses.json); at the end of a build that left the file as it was " +
                      $"{left[0]:0.000} to {left[left.Length - 1]:0.000} ms, middle {left[left.Length / 2]:0.000}");
            Assert.Less(took[took.Length / 2], 50, "a load of the scripts, and the build that changed the file, hold them in a few milliseconds");
            Assert.Less(left[left.Length / 2], 1, "...and a build that left it alone looks at its time");
        }

        // Two builds, and Unity's compile and a load of the scripts twice: 122 s on a loaded machine and past Unity's
        // own 180 s for a test on a more loaded one. The limit is
        // for a hang, as LiveTests' is.
        [UnityTest, Timeout(900000)]
        public IEnumerator APurrFileThatUsesAFieldOtherwiseHasTheScriptsCompiledAgainOnce()
        {
            // The view no longer reads the field: the build says so, and the scripts were compiled when it did
            HintTests.Keep(HailsFile);
            var path = Path.Combine(PurrSettings.ProjectFolder, HailsFile);
            var text = File.ReadAllText(path);
            StringAssert.Contains("scout.hailed + 100", text);
            File.WriteAllText(path, text.Replace("scout.hailed + 100", "100"));
            AssetDatabase.ImportAsset(HailsFile, ImportAssetOptions.ForceUpdate);
            HintTests.Built("the game builds with a view that no longer reads the field");
            Assert.AreEqual("hailed:read>none", Stale(Folder));
            Assert.IsFalse(HintTests.Compiling, "a build in a batch run says so and compiles nothing under the run");
            // Asked as an editor asks while its game plays: the field and when the scripts are compiled are said,
            // once, and nothing compiles under the match. (The line's two lines are matched with `(?s)` in the
            // pattern: an expected log keeps its pattern's text and none of a Regex's options.)
            LogAssert.Expect(LogType.Warning, new Regex("(?s)\\[Local\\] Identities\\.Scout\\.hailed is no longer used by simulated code.*The scripts compile again when Play ends"));
            Assert.IsFalse(PurrLocalUses.Ask(PurrLocalUses.Then.WhenPlayEnds), "under a match that plays, no compile is asked for");
            Assert.IsFalse(PurrLocalUses.Ask(PurrLocalUses.Then.WhenPlayEnds), "...and it is said once");
            Assert.IsFalse(HintTests.Compiling, "nothing compiles under the match");
            Assert.AreEqual("hailed:read>none", Stale(Folder), "the scripts are still as they were compiled, for the compile that Play's end asks for");
            Assert.IsTrue(PurrLocalUses.Ask(true), "asked as an editor with a window asks after its build, or as Play ends, the scripts compile again");
            yield return new WaitForDomainReload();

            // (nothing a test held is kept through the load: read again)
            CollectionAssert.Contains(File.ReadAllLines(Record), Line("Identities.Scout", "hailed", "Identities.Game", "none", "none"), "compiled again, the scripts go by what the build says");
            Assert.AreEqual("", Stale(Folder));
            Assert.IsFalse(PurrLocalUses.Ask(true), "...and nothing more is asked");
            yield return null;
            Assert.IsFalse(HintTests.Compiling, "the scripts were compiled once");

            // And back: the view reads it again
            Assert.IsTrue(HintTests.PutBack(HailsFile), "the view as it was");
            HintTests.Built("the game builds as it was");
            Assert.AreEqual("hailed:none>read", Stale(Folder));
            Assert.IsTrue(PurrLocalUses.Ask(true));
            yield return new WaitForDomainReload();
            CollectionAssert.Contains(File.ReadAllLines(Record), Line("Identities.Scout", "hailed", "Identities.Game", "none", "read"));
            Assert.AreEqual("", Stale(Folder));
        }
    }
}
