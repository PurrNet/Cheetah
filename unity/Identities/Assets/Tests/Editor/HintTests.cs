// The thread hints of the game's C#, held to the schedule of the game the editor built (PurrHints): a line that keeps
// its method on one thread in this game is said in the Console at its file, line and column, once, as no error, and
// marked on its method in the Schedule window; a line the schedule frees is said nowhere; a hint goes when the game
// or the line is fixed, and moves with its line. The game's Link (under another link in its prefab) writes
// `transform.position` and is kept on one thread for it; its Raft writes it and is not.
//
// Two of these go through Unity's own compile and a load of the scripts, as a developer's fix does: nothing a test
// holds in a local is kept through one, so what they need after it is read again, and what they changed is kept in
// Temp/HintTests until it is put back.

using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    public class HintTests
    {
        const string LinkFile = "Assets/Game/Link.cs";
        const string RaftFile = "Assets/Game/Raft.cs";
        const string ChainPrefab = "Assets/Prefabs/Chain.prefab";
        const string Said = "hint PCS0900";

        static string Project => PurrSettings.ProjectFolder;
        static string HintsFile => Path.Combine(Project, "Library/Purr/csharp/Identities.Game.purr.hints");

        [OneTimeSetUp]
        public void TheGameIsBuilt()
        {
            // Unity's test framework sets a fixture up again when one of its tests has the scripts loaded again. The
            // one test that looks at a load no build follows keeps the compile's file aside through it (KeptHints),
            // and nothing is built for it here
            if (File.Exists(KeptHints)) return;
            Built("the game builds");
        }

        internal static void Built(string what)
        {
            Assert.IsTrue(PurrBuild.Now(), what + ": " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        }

        // A file of the game's as it was before a test changed it, kept where a load of the scripts leaves it
        static string KeptAt(string file) => Path.Combine(Project, "Temp", "HintTests", Path.GetFileName(file));

        internal static void Keep(string file)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(KeptAt(file)));
            File.Copy(Path.Combine(Project, file), KeptAt(file), true);
        }

        internal static bool PutBack(string file)
        {
            if (!File.Exists(KeptAt(file))) return false;
            File.Copy(KeptAt(file), Path.Combine(Project, file), true);
            File.Delete(KeptAt(file));
            AssetDatabase.ImportAsset(file, ImportAssetOptions.ForceUpdate);
            return true;
        }

        // A test that failed between its change and its own putting back leaves the game as the next one expects it
        [TearDown]
        public void WhatATestChangedIsPutBack()
        {
            var prefab = PutBack(ChainPrefab);
            var code = PutBack(LinkFile);
            var hints = PutBackHints();
            if (prefab || code || hints) Debug.Log("HintTests: put back what a test that failed had changed");
            // ...and the Console as a build of the compile's own file leaves it
            if (hints) PurrBuild.Now();
        }

        // The compile's own file of hints as it was before a test wrote it as another compile would have, and the
        // project building while it is edited, as it does unless a test said otherwise
        static string KeptHints => Path.Combine(Project, "Temp", "HintTests", "kept.purr.hints");

        static bool PutBackHints()
        {
            PurrSettings.instance.buildWhileEditing = true;
            if (!File.Exists(KeptHints)) return false;
            File.Copy(KeptHints, HintsFile, true);
            File.Delete(KeptHints);
            return true;
        }

        // The hints held about a place in the world (PCS0900), which most of these tests are about: the game's
        // coroutine has a hint of its own held beside them (PCS0915, ACoroutinesStartIsHinted...)
        static List<PurrHint> Held => PurrHints.Held.Where(h => h.id == "PCS0900").ToList();

        // Whether the window marks a line of the schedule with a hint that is in `file`
        static bool Marked(string file) =>
            PurrSchedule.Lines.Any(spans => spans.Any(span => span.text.Contains("<- hint")) && spans.Any(span => span.text.StartsWith(file + ":", StringComparison.Ordinal)));

        // Whether Unity is compiling the game's C# or about to load what it compiled: a build that changed the
        // game's generated C# asks for both (the second is the editor's own to say, and not public)
        internal static bool Compiling
        {
            get
            {
                if (EditorApplication.isCompiling) return true;
                var asked = typeof(UnityEditorInternal.InternalEditorUtility).GetMethod("IsScriptReloadRequested", BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic);
                return asked != null && (bool)asked.Invoke(null, null);
            }
        }

        // Where the game's Link writes its place in the world: the line and the column of `transform.position`, from 1
        static (int line, int column) Written(string file)
        {
            var lines = File.ReadAllLines(Path.Combine(Project, file));
            var at = Array.FindIndex(lines, line => line.Contains("transform.position +="));
            Assert.GreaterOrEqual(at, 0, $"{file} writes transform.position");
            return (at + 1, lines[at].IndexOf("transform.position", StringComparison.Ordinal) + 1);
        }

        internal struct Entry
        {
            public string message, file;
            public int line, column, mode;
        }

        // The Console's entries, read as its window reads them (UnityEditor.LogEntries, internal): every entry,
        // whatever the Console's own settings on this machine hide (they are set to show all for the read, and put
        // back). Null where this Unity's differ, with what it lacks in `Unreadable`: the tests then hold what the
        // package says it told the Console, and say so.
        internal static string Unreadable;

        internal static List<Entry> Console()
        {
            const BindingFlags any = BindingFlags.Static | BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;
            var editor = typeof(EditorWindow).Assembly;
            Type entries = editor.GetType("UnityEditor.LogEntries"), entry = editor.GetType("UnityEditor.LogEntry");
            MethodInfo start = entries?.GetMethod("StartGettingEntries", any), end = entries?.GetMethod("EndGettingEntries", any),
                get = entries?.GetMethod("GetEntryInternal", any), filter = entries?.GetMethod("GetFilteringText", any),
                setFilter = entries?.GetMethod("SetFilteringText", any);
            var flags = entries?.GetProperty("consoleFlags", any);
            FieldInfo message = entry?.GetField("message", any), file = entry?.GetField("file", any), line = entry?.GetField("line", any),
                column = entry?.GetField("column", any), mode = entry?.GetField("mode", any);
            var lacking = new (string name, object member)[]
            {
                ("LogEntries", entries), ("LogEntry", entry), ("StartGettingEntries", start), ("EndGettingEntries", end), ("GetEntryInternal", get),
                ("GetFilteringText", filter), ("SetFilteringText", setFilter), ("consoleFlags", flags), ("LogEntry.message", message), ("LogEntry.file", file),
                ("LogEntry.line", line), ("LogEntry.column", column), ("LogEntry.mode", mode),
            }.Where(one => one.member == null).Select(one => one.name).ToArray();
            if (lacking.Length != 0 || !flags.CanWrite)
            {
                Unreadable = lacking.Length != 0 ? "UnityEditor has no " + string.Join(", ", lacking) : "LogEntries.consoleFlags can't be set";
                return null;
            }
            // ConsoleWindow.ConsoleFlags: Collapse = 1, and the three levels (LogLevelLog, LogLevelWarning, LogLevelError)
            const int collapse = 1, levels = 128 | 256 | 512;
            var had = Convert.ToInt32(flags.GetValue(null));
            var filtered = (string)filter.Invoke(null, null) ?? "";
            var read = new List<Entry>();
            try
            {
                flags.SetValue(null, (had | levels) & ~collapse);
                if (filtered.Length != 0) setFilter.Invoke(null, new object[] { "" });
                var count = (int)start.Invoke(null, null);
                try
                {
                    for (var row = 0; row < count; row++)
                    {
                        var one = Activator.CreateInstance(entry, true);
                        get.Invoke(null, new[] { row, one });
                        read.Add(new Entry
                        {
                            message = (string)message.GetValue(one) ?? "", file = (string)file.GetValue(one) ?? "",
                            line = Convert.ToInt32(line.GetValue(one)), column = Convert.ToInt32(column.GetValue(one)), mode = Convert.ToInt32(mode.GetValue(one)),
                        });
                    }
                }
                finally
                {
                    end.Invoke(null, null);
                }
            }
            catch (Exception e)
            {
                Unreadable = "reading UnityEditor.LogEntries threw " + (e.InnerException ?? e).GetType().Name + ": " + (e.InnerException ?? e).Message;
                return null;
            }
            finally
            {
                flags.SetValue(null, had);
                if (filtered.Length != 0) setFilter.Invoke(null, new object[] { filtered });
            }
            return read;
        }

        // The Console's entries of the hint, or what the package says it told the Console where they can't be read
        static string[] InConsole(out List<Entry> entries)
        {
            entries = Console()?.Where(e => e.message.Contains(Said)).ToList();
            return entries != null ? entries.Select(e => e.message).ToArray() : PurrHints.Said.Where(s => s.Contains(Said)).ToArray();
        }

        [Test]
        public void AHintTheScheduleHoldsIsSaidOnceAtItsLineAsNoError()
        {
            var (line, column) = Written(LinkFile);
            Assert.AreEqual(1, Held.Count, "one hint about a place holds in this game:\n" + string.Join("\n", PurrHints.Held));
            var hint = Held[0];
            Assert.AreEqual("PCS0900", hint.id);
            Assert.AreEqual(LinkFile, hint.file, "the C# file by its path in the project");
            Assert.AreEqual(line, hint.line);
            Assert.AreEqual(column, hint.column);
            CollectionAssert.AreEqual(new[] { "Identities.Link.Drift" }, hint.methods, "the method the schedule keeps on one thread for it, as the schedule names it");
            StringAssert.Contains("Write `transform.localPosition`", hint.message, "the hint says what to write");

            // The Console: one entry, at the line, a warning of the compiler's kind and no error
            var said = InConsole(out var entries);
            Assert.AreEqual(1, said.Length, "the Console has the hint once:\n" + string.Join("\n", said));
            StringAssert.StartsWith($"{LinkFile}({line},{column}): {Said}: ", said[0]);
            StringAssert.Contains("See `Identities.Link.Drift` in Tools > PurrNet Cheetah > Schedule", said[0], "it says where the reason is, by the method's C# name");
            const int errors = 1 | 2 | 16 | 256 | 2048 | 8192 | 131072, compileWarning = 4096; // ConsoleWindow.Mode
            if (entries != null)
            {
                StringAssert.EndsWith(LinkFile, entries[0].file.Replace('\\', '/'));
                Assert.AreEqual(line, entries[0].line, "a double click opens the line");
                Assert.AreEqual(column, entries[0].column);
                Assert.AreEqual(0, entries[0].mode & errors, "it is no error");
                Assert.AreNotEqual(0, entries[0].mode & compileWarning, "it is an entry of the kind C#'s own warnings are");
            }
            Debug.Log($"[measured] the Console's entries of the hints, Unity {Application.unityVersion}: " +
                      (entries != null ? "read back from the Console (file, line, column and kind)" : $"not readable here ({Unreadable}): what the package says it told the Console was held instead"));
            // No error of the build's, and not among what the build says needs fixing
            Assert.IsFalse(PurrBuild.HasErrors);
            Assert.IsFalse(PurrBuild.Messages.Any(m => m.text.Contains("PCS0900")), "a hint is not one of the build's messages");
            CollectionAssert.IsEmpty(PurrHints.Contradicted, "the lowering said nothing the schedule contradicts");
        }

        [Test]
        public void NothingIsSaidOfALineTheScheduleFrees()
        {
            // The compile wrote the hint of the raft's line too: only the whole game decides it
            var written = File.ReadAllLines(HintsFile).Where(l => l.Contains("/Raft.cs\t")).ToArray();
            Assert.AreEqual(1, written.Length, "the compile asks the schedule about the raft's line:\n" + File.ReadAllText(HintsFile));
            StringAssert.StartsWith("asks\tPCS0900\t", written[0]);
            // ...and the schedule runs its method across threads
            Assert.IsTrue(PurrSchedule.Now(), PurrSchedule.Text);
            var text = PurrSchedule.Text.Split('\n');
            var stage = Array.FindIndex(text, l => l.StartsWith("stage") && l.Contains("Identities.Raft.Float"));
            Assert.GreaterOrEqual(stage, 0, PurrSchedule.Text);
            for (var at = stage + 1; at < text.Length && text[at].StartsWith(" "); at++) StringAssert.DoesNotContain("on one thread", text[at]);
            // So nothing says it: not the hints held, not the Console, not the window
            Assert.IsFalse(PurrHints.Held.Any(h => h.file == RaftFile));
            Assert.IsFalse(PurrHints.Said.Any(s => s.Contains("Raft")));
            Assert.IsFalse((Console() ?? new List<Entry>()).Any(e => e.message.Contains("Raft.cs(")));
            Assert.IsFalse(PurrSchedule.Lines[stage].Any(span => span.text.Contains("hint")), "the window marks nothing on a method the schedule frees");
        }

        [Test]
        public void ABuildThatFindsTheHintStillHeldSaysNothingNew()
        {
            var before = InConsole(out _);
            Assert.AreEqual(1, before.Length);
            // The game changes (a comment in its Purr), so purr builds it again
            var purr = Path.Combine(Project, "Assets/Game/Chains.purr");
            var was = File.ReadAllText(purr);
            try
            {
                File.WriteAllText(purr, was + "// changed by HintTests\n");
                var builds = PurrBuild.Builds;
                Built("the game builds again");
                Assert.Greater(PurrBuild.Builds, builds);
                CollectionAssert.AreEqual(before, InConsole(out _), "the build said nothing new of a hint that still holds at its place");
                // ...and a build with nothing changed at all
                Built("the game builds with nothing changed");
                CollectionAssert.AreEqual(before, InConsole(out _));
            }
            finally
            {
                File.WriteAllText(purr, was);
            }
            Built("the game builds as it was");
            CollectionAssert.AreEqual(before, InConsole(out _));
        }

        // A Console set to clear itself as Unity compiles (its Clear menu's Clear on Recompile, each user's own
        // setting: one machine's Console keeps its entries, a build server's with no settings of its own may not)
        // loses a hint's entry at each compile though the hint holds. The package hears the compile begin, and says
        // what holds again, once. Here the flag is set for the test alone, Unity's own call at a compile's start is
        // made (ConsoleWindow.ClearConsoleOnRecompile, internal: EditorCompilation.CompileScriptsWithSettings calls
        // it and then raises compilationStarted), and the package's handlers are called as the compile, the
        // scripts' load and a build's end call them. Where the Console keeps its entries nothing is said again, and
        // an entry the developer cleared stays cleared.
        [Test]
        public void AHintUnityClearedAsACompileBeganIsSaidAgainOnce()
        {
            const BindingFlags any = BindingFlags.Static | BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;
            var editor = typeof(EditorWindow).Assembly;
            var flags = editor.GetType("UnityEditor.LogEntries")?.GetProperty("consoleFlags", any);
            var clearAll = editor.GetType("UnityEditor.LogEntries")?.GetMethod("Clear", any);
            var compileClears = editor.GetType("UnityEditor.ConsoleWindow")?.GetMethod("ClearConsoleOnRecompile", any);
            var named = editor.GetType("UnityEditor.ConsoleWindow+ConsoleFlags");
            if (flags == null || !flags.CanWrite || clearAll == null || compileClears == null || named == null || !Enum.IsDefined(named, "ClearOnRecompile") || Console() == null)
                Assert.Ignore($"Unity {Application.unityVersion} has not the Console's flags, its Clear or its clear at a compile's start as they are read here (internal): {Unreadable}");
            var clearOnRecompile = Convert.ToInt32(Enum.Parse(named, "ClearOnRecompile"));
            var had = Convert.ToInt32(flags.GetValue(null));
            Debug.Log($"[measured] the Console's flags as this editor's user has them, Unity {Application.unityVersion}: 0x{had:x}, Clear on Recompile {((had & clearOnRecompile) != 0 ? "on" : "off")}");
            // The package hears each compile of Unity's begin (the event's own list, where this Unity keeps it so)
            var hears = typeof(UnityEditor.Compilation.CompilationPipeline).GetField("compilationStarted", any)?.GetValue(null) as Delegate;
            if (hears != null) Assert.IsTrue(hears.GetInvocationList().Any(one => one.Method.DeclaringType == typeof(PurrHints)), "the package hears Unity's compiles begin");

            var (line, column) = Written(LinkFile);
            int InAll() => Console().Count(e => e.message.Contains("): hint PCS09"));
            var all = PurrHints.Said.Count;
            Assert.AreEqual(1, InConsole(out _).Length, "the hint is said before any compile");
            Assert.AreEqual(all, InAll(), "...as each hint that holds is, once");
            try
            {
                // A Console that keeps its entries: the compile's start clears nothing, and nothing is said again
                flags.SetValue(null, had & ~clearOnRecompile);
                Assert.IsFalse(PurrBuild.ClearsOnRecompile);
                compileClears.Invoke(null, null);
                PurrHints.CompileBegan(null);
                PurrHints.Built(false); // As the scripts' load does, and the compile's end
                Assert.AreEqual(all, InAll(), "each entry stayed, and none was said again");

                // One that clears itself: Unity's call takes the entries, which the package's record still has
                flags.SetValue(null, had | clearOnRecompile);
                Assert.IsTrue(PurrBuild.ClearsOnRecompile);
                compileClears.Invoke(null, null);
                Assert.AreEqual(0, InAll(), "Unity cleared the Console as its compile began, the hints' entries with the rest");
                Assert.AreEqual(all, PurrHints.Said.Count, "...which the package did not take away");
                PurrHints.CompileBegan(null);
                PurrHints.Built(false);
                var said = InConsole(out var entries);
                Assert.AreEqual(1, said.Length, "the hint that holds is said again, once:\n" + string.Join("\n", said));
                StringAssert.StartsWith($"{LinkFile}({line},{column}): {Said}: ", said[0]);
                StringAssert.Contains("See `Identities.Link.Drift` in Tools > PurrNet Cheetah > Schedule", said[0], "in the words it was first said in");
                StringAssert.EndsWith(LinkFile, entries[0].file.Replace('\\', '/'));
                Assert.AreEqual(line, entries[0].line, "a double click opens the line still");
                Assert.AreEqual(column, entries[0].column);
                Assert.AreEqual(all, InAll(), "...and each of the others is");
                // ...and no more by the next load of the scripts, or the next build's end
                PurrHints.Built(false);
                PurrHints.Built(true);
                Assert.AreEqual(all, InAll(), "each is there once");

                // The developer's own Clear, on a Console that keeps its entries through a compile: it stays cleared
                flags.SetValue(null, had & ~clearOnRecompile);
                clearAll.Invoke(null, null);
                Assert.AreEqual(0, InAll());
                PurrHints.CompileBegan(null);
                PurrHints.Built(false);
                PurrHints.Built(true);
                Assert.AreEqual(0, InAll(), "an entry the developer cleared stays cleared");

                // ...until a compile clears the Console: what holds is what it has after, by a build's end too
                flags.SetValue(null, had | clearOnRecompile);
                compileClears.Invoke(null, null);
                PurrHints.CompileBegan(null);
                PurrHints.Built(true);
                Assert.AreEqual(all, InAll());
                Assert.AreEqual(1, InConsole(out _).Length);
            }
            finally
            {
                // Where the test failed: each hint that holds in the Console once, as the tests after this one find it
                try
                {
                    if (InAll() != all)
                    {
                        flags.SetValue(null, had | clearOnRecompile);
                        compileClears.Invoke(null, null);
                        PurrHints.CompileBegan(null);
                        PurrHints.Built(true);
                    }
                }
                finally
                {
                    // The Console's flags as this editor's user has them, whatever happened above: they are the
                    // user's own preference, kept beyond this run
                    flags.SetValue(null, had);
                }
            }
        }

        // What a build's end costs here: the schedule beside the build read, with its hints, and the Console's entries and
        // the IDEs' file, for this game and for a game of a thousand systems more
        [Test]
        public void TheHintsCostABuildLittle()
        {
            var schedule = File.ReadAllText(PurrScheduleFile.Written);
            var lines = new System.Text.StringBuilder("\"lines\": [\n");
            var systems = new System.Text.StringBuilder("\"systems\": [\n");
            for (var i = 0; i < 1000; i++)
            {
                var place = $"\"file\": \"{Project.Replace('\\', '/')}/Assets/Game/Big.cs\", \"line\": {i + 1}, \"column\": 5";
                lines.Append($"{{\"spans\": [{{\"text\": \"stage 3  \"}}, {{\"text\": \"Big.System{i}\", {place}}}, {{\"text\": \"  (per entity)\"}}]}},\n");
                lines.Append($"{{\"spans\": [{{\"text\": \"         writes \"}}, {{\"text\": \"Big.Component{i}\", {place}}}]}},\n");
                systems.Append($"{{\"name\": \"Big.System{i}\", {place}, \"purr\": \"Big.System{i}\", \"kind\": \"(per entity)\", \"threads\": \"\"}},\n");
            }
            var bigger = schedule.Replace("\"lines\": [\n", lines.ToString()).Replace("\"systems\": [\n", systems.ToString());
            double[] Timed(Action what)
            {
                what();
                var took = new double[15];
                for (var run = 0; run < took.Length; run++)
                {
                    var watch = System.Diagnostics.Stopwatch.StartNew();
                    what();
                    took[run] = watch.Elapsed.TotalMilliseconds;
                }
                Array.Sort(took);
                return took;
            }
            PurrScheduleFile read = null;
            var small = Timed(() => read = PurrScheduleFile.Read());
            var systemsHere = read.systems.Length;
            var large = Timed(() => read = PurrScheduleFile.Parse(bigger));
            Assert.AreEqual(systemsHere + 1000, read.systems.Length);
            Assert.AreEqual(1, read.hints.Count(h => h.id == "PCS0900"));
            var whole = Timed(() => PurrHints.Built(true));
            Assert.AreEqual(1, InConsole(out _).Length, "the same build again says nothing again");
            string Of(double[] took) => $"{took[0]:0.00} to {took[took.Length - 1]:0.00} ms, middle {took[took.Length / 2]:0.00}";
            Debug.Log($"[measured] the schedule read at a build's end, Unity {Application.unityVersion}, 15 runs each: this game's ({schedule.Length / 1024.0:0.0} KiB) {Of(small)}; " +
                      $"a thousand systems more ({bigger.Length / 1024.0:0.0} KiB) {Of(large)}; all a build's end does here (the Console's entries and the IDEs' file too) {Of(whole)}");
            // The quickest of them: what it costs, where the others have what else the machine does in them too
            Assert.Less(large[0], 100, "a thousand systems' schedule is read in well under a tenth of a second");
        }

        [Test]
        public void TheScheduleWindowMarksTheMethodWithALinkToTheLine()
        {
            var (line, column) = Written(LinkFile);
            Assert.IsTrue(PurrSchedule.Now(), PurrSchedule.Text);
            var marked = PurrSchedule.Lines.Select((spans, at) => (spans, at))
                .Where(l => l.spans.Any(span => span.text.Contains("<- hint")) && l.spans.Last().text.StartsWith("Link.cs:", StringComparison.Ordinal)).ToArray();
            Assert.AreEqual(1, marked.Length, "one line of the schedule is marked for the link's hint");
            var spans = marked[0].spans;
            StringAssert.StartsWith("stage", spans[0].text, "the mark is on the line that names the method");
            Assert.IsTrue(spans.Any(span => span.text == "Identities.Link.Drift"), "...which is the hint's");
            var link = spans.Last();
            Assert.AreEqual($"Link.cs:{line}", link.text);
            Assert.IsTrue(link.place.Known);
            Assert.AreEqual(LinkFile, link.place.file);
            Assert.AreEqual(line, link.place.line, "a click on the mark opens the C# line");
            Assert.AreEqual(column, link.place.column);
            StringAssert.StartsWith("PCS0900: Writing `transform.position` keeps `Drift` on one thread", link.tip, "pointed at, the mark says the hint");
            StringAssert.Contains($"   <- hint: Link.cs:{line}", PurrSchedule.Text, "...and a copy of the text has it");
            Assert.AreEqual(PurrSchedule.Text.Split('\n').Length, PurrSchedule.Lines.Count);
        }

        // The game's own fix, in its prefab. With nothing under anything the game has no hierarchy, which its generated
        // C# says too (the schema's hash, and the hierarchy's types): Unity compiles that and loads the scripts again,
        // here as for a developer, so this also holds that an entry is neither lost nor said twice by a compile.
        [UnityTest, Timeout(900000)]
        public IEnumerator AHintGoesOnceNothingCanBeAboveALinkAndComesBackWhenOneCan()
        {
            Assert.AreEqual(1, InConsole(out _).Length);
            Keep(ChainPrefab);
            // The chain's lower link is taken out from under the upper one
            var root = PrefabUtility.LoadPrefabContents(ChainPrefab);
            UnityEngine.Object.DestroyImmediate(root.transform.Find("Lower").gameObject);
            PrefabUtility.SaveAsPrefabAsset(root, ChainPrefab);
            PrefabUtility.UnloadPrefabContents(root);
            Built("the game builds with one link in its chain");
            CollectionAssert.IsEmpty(Held, "nothing is above a link now, and the schedule frees the method");
            CollectionAssert.IsEmpty(InConsole(out _), "the Console's entry went with it");
            Assert.IsTrue(PurrSchedule.Now(), PurrSchedule.Text);
            Assert.IsFalse(Marked("Link.cs"), "...and the window's mark");
            yield return null;
            if (Compiling) yield return new WaitForDomainReload();
            yield return null;
            CollectionAssert.IsEmpty(Held, "the scripts loaded again, and nothing holds still");
            CollectionAssert.IsEmpty(InConsole(out _));

            Assert.IsTrue(PutBack(ChainPrefab));
            Built("the game builds with its chain again");
            Assert.AreEqual(1, Held.Count, "with a link under a link again, the hint holds again");
            Assert.AreEqual(1, InConsole(out _).Length, "...and is said again, once");
            yield return null;
            if (Compiling) yield return new WaitForDomainReload();
            yield return null;
            yield return null;
            Assert.AreEqual(1, Held.Count, "the scripts loaded again, and the hint holds still");
            var said = InConsole(out var entries);
            Assert.AreEqual(1, said.Length, "Unity's compile neither took the entry away nor had it said again:\n" + string.Join("\n", said));
            Debug.Log($"[measured] a hint's entry through Unity's compile and a load of the scripts, Unity {Application.unityVersion}: " +
                      (entries != null ? "still in the Console, once" : $"the Console isn't readable here ({Unreadable}): the package's own record has it once"));
        }

        // The line's own fix, the one the hint names, through Unity's compile: the analyzer writes the hints again
        // without the line, and the entry goes as the scripts load; written as it was, the line has its hint again
        // after the build that follows. (A game none of whose code writes a place in the world has other generated C#
        // than one that does, so each of the two builds is followed by a compile of Unity's as well.)
        [UnityTest, Timeout(900000)]
        public IEnumerator AHintGoesWithTheFixOfItsLineInUnitysOwnCompileAndComesBackWithTheLine()
        {
            Assert.AreEqual(1, InConsole(out _).Length, "the hint is said before the fix");
            Keep(LinkFile);
            var code = File.ReadAllText(Path.Combine(Project, LinkFile));
            StringAssert.Contains("transform.position +=", code);
            // The place under the parent, which no other entity's code reads
            File.WriteAllText(Path.Combine(Project, LinkFile), code.Replace("transform.position +=", "transform.localPosition +="));
            yield return new RecompileScripts();
            for (var frame = 0; frame < 10 && InConsole(out _).Length != 0; frame++) yield return null;
            Assert.IsFalse(File.ReadAllText(HintsFile).Contains("/Link.cs\t"), "the compile asks nothing of the fixed line:\n" + File.ReadAllText(HintsFile));
            CollectionAssert.IsEmpty(InConsole(out _), "the entry went with the compile of the fix");
            Built("the game builds with the line fixed");
            CollectionAssert.IsEmpty(Held);
            CollectionAssert.IsEmpty(InConsole(out _));
            Assert.IsTrue(PurrSchedule.Now(), PurrSchedule.Text);
            Assert.IsFalse(Marked("Link.cs"), "the window marks nothing");
            yield return null;
            if (Compiling) yield return new WaitForDomainReload();
            yield return null;

            // The line is written as it was
            Assert.IsTrue(PutBack(LinkFile));
            yield return new RecompileScripts();
            yield return null;
            Built("the game builds with the line as it was");
            yield return null;
            if (Compiling) yield return new WaitForDomainReload();
            yield return null;
            yield return null;
            var (line, column) = Written(LinkFile);
            Assert.AreEqual(1, Held.Count, "the line has its hint again");
            var said = InConsole(out _);
            Assert.AreEqual(1, said.Length, "...said once:\n" + string.Join("\n", said));
            StringAssert.StartsWith($"{LinkFile}({line},{column}): {Said}: ", said[0]);
        }

        // A project that does not build while it is edited (PurrSettings.buildWhileEditing off) has no build after a
        // compile to take an entry away: the entry of a hint the compile's file no longer has goes as the scripts
        // load all the same (PurrHints.Loaded). The file is written here as the compile of a fix would leave it, and
        // the scripts are loaded again with nothing compiled. (Nothing a test held is kept through the load, and the
        // fixture is set up again after it: TheGameIsBuilt builds nothing while this test has the file kept aside.)
        [UnityTest]
        public IEnumerator WithNoBuildAfterACompileAnEntryStillGoesAsTheScriptsLoad()
        {
            Assert.AreEqual(1, InConsole(out _).Length, "the hint is said before the scripts load");
            Directory.CreateDirectory(Path.GetDirectoryName(KeptHints));
            File.Copy(HintsFile, KeptHints, true);
            var was = File.ReadAllText(HintsFile);
            var links = was.Split('\n').Single(l => l.Contains("Link.cs\t"));
            File.WriteAllText(HintsFile, was.Replace(links + "\n", ""));
            PurrSettings.instance.buildWhileEditing = false;
            EditorUtility.RequestScriptReload();
            yield return new WaitForDomainReload();

            for (var frame = 0; frame < 10 && InConsole(out _).Length != 0; frame++) yield return null;
            Assert.IsFalse(PurrSettings.instance.buildWhileEditing, "the project still builds only when asked");
            Assert.AreEqual(0, PurrBuild.Builds, "no build was made since the scripts loaded");
            Assert.IsFalse(PurrBuild.Building, "...and none is going on");
            CollectionAssert.IsEmpty(InConsole(out _), "the entry went as the scripts loaded");
            Assert.IsTrue(PutBackHints(), "the compile's file as it was");
            Built("the game builds as it was");
            Assert.AreEqual(1, InConsole(out _).Length, "the build says the hint again, once");
        }

        // A coroutine started in a [Simulate] method (Fuse.Tend). Whether that keeps the method on one thread is the
        // schedule's to say: the hint asks it, as the hint about a place does, so it is said where the schedule gives
        // that reason for the method. The schedule of a game that starts such a task has lines of its own, under the
        // method (`starts ...`) and after the methods (each task that reaches other objects): the hint is held by
        // the method's own line among them, said once in the Console at the start, and marked in the window on the
        // line that names the method and on no other.
        [Test]
        public void ACoroutinesStartIsHintedWhereTheScheduleKeepsItsMethodOnOneThread()
        {
            const string file = "Assets/Game/Fuse.cs";
            var code = File.ReadAllLines(Path.Combine(Project, file));
            var at = Array.FindIndex(code, l => l.Contains("StartCoroutine(Burn())"));
            Assert.GreaterOrEqual(at, 0, $"{file} starts its coroutine");
            int line = at + 1, column = code[at].IndexOf("StartCoroutine", StringComparison.Ordinal) + 1;

            // The compile asks the schedule, by the schedule's own words for a method that starts tasks
            var written = File.ReadAllLines(HintsFile).Where(l => l.Contains("/Fuse.cs\t")).ToArray();
            Assert.AreEqual(1, written.Length, "the compile asks the schedule about the start:\n" + File.ReadAllText(HintsFile));
            var asked = written[0].Split('\t');
            Assert.AreEqual(8, asked.Length, written[0]);
            Assert.AreEqual("asks", asked[0]);
            Assert.AreEqual("PCS0915", asked[1]);
            Assert.AreEqual("Identities.Fuse_Tend", asked[5], "...of the method, by the name the schedule has for it");
            Assert.AreEqual("it changes text or lists and starts tasks", asked[6], "...by the first words of the schedule's reason");

            // The schedule: the method's own reason, and its lines of the task the method starts
            Assert.IsTrue(PurrSchedule.Now(), PurrSchedule.Text);
            var text = PurrSchedule.Text.Split('\n');
            var stage = Array.FindIndex(text, l => l.StartsWith("stage") && l.Contains("Identities.Fuse.Tend"));
            Assert.GreaterOrEqual(stage, 0, PurrSchedule.Text);
            var own = new List<string>();
            for (var next = stage + 1; next < text.Length && text[next].StartsWith(" "); next++) own.Add(text[next].Trim());
            Assert.IsTrue(own.Any(l => l.StartsWith("on one thread: it changes text or lists and starts tasks")), "the schedule's reason is the one the hint asks for:\n" + string.Join("\n", own));
            Assert.IsTrue(own.Any(l => l.StartsWith("starts ")), "the schedule says what the method starts:\n" + string.Join("\n", own));
            StringAssert.Contains("Tasks that take the World reach other entities as they go on", PurrSchedule.Text, "...and what the task reaches as it goes on");
            Assert.AreEqual(text.Length, PurrSchedule.Lines.Count, "a line of the text is a line of the window, with those too");

            // Held, by the method the schedule names. (The Timer's OnTick starts three coroutines, and the schedule
            // keeps it on one thread for that too: each start has the hint, held as this one is.)
            var held = PurrHints.Held.Where(h => h.id == "PCS0915" && h.file == file).ToList();
            Assert.AreEqual(1, held.Count, "the coroutine's hint holds:\n" + string.Join("\n", PurrHints.Held));
            Assert.AreEqual(3, PurrHints.Held.Count(h => h.id == "PCS0915" && h.file == "Assets/Game/Timer.cs"), "each start in the Timer's OnTick is hinted too:\n" + string.Join("\n", PurrHints.Held));
            // ...and the Stops scene's: the Lantern's two starts in its Tick, and the Snuffer's two stops of the
            // lantern's coroutines in its own, which end their tasks
            Assert.AreEqual(2, PurrHints.Held.Count(h => h.id == "PCS0915" && h.file == "Assets/Game/Lantern.cs"), "each start in the Lantern's Tick is hinted:\n" + string.Join("\n", PurrHints.Held));
            Assert.AreEqual(2, PurrHints.Held.Count(h => h.id == "PCS0915" && h.file == "Assets/Game/Snuffer.cs"), "each stop of the lantern's coroutines is hinted:\n" + string.Join("\n", PurrHints.Held));
            Assert.AreEqual(8, PurrHints.Held.Count(h => h.id == "PCS0915"), "and no other start or stop in the game is:\n" + string.Join("\n", PurrHints.Held));
            Assert.AreEqual(file, held[0].file);
            Assert.AreEqual(line, held[0].line);
            Assert.AreEqual(column, held[0].column);
            CollectionAssert.AreEqual(new[] { "Identities.Fuse.Tend" }, held[0].methods);
            StringAssert.Contains("keeps `Tend` on one thread", held[0].message);
            StringAssert.Contains("send an event instead", held[0].message, "the hint says what can be done about it today");

            // The Console: once, at the start, as the other hint is
            var said = (Console()?.Where(e => e.message.Contains("hint PCS0915")).Select(e => e.message) ?? PurrHints.Said.Where(s => s.Contains("hint PCS0915"))).Where(s => s.StartsWith(file + "(", StringComparison.Ordinal)).ToArray();
            Assert.AreEqual(1, said.Length, "the Console has the hint once:\n" + string.Join("\n", said));
            StringAssert.StartsWith($"{file}({line},{column}): hint PCS0915: ", said[0]);
            StringAssert.Contains("See `Identities.Fuse.Tend` in Tools > PurrNet Cheetah > Schedule", said[0]);

            // The window: one mark, on the line that names the method; none on a line of the task's, nor where the reason
            // for the one thread says the start's place
            var marked = PurrSchedule.Lines.Select((spans, index) => (spans, index)).Where(l => l.spans.Any(span => span.tip != null && span.text.StartsWith("Fuse.cs:", StringComparison.Ordinal))).ToArray();
            Assert.AreEqual(1, marked.Length, "one line of the schedule is marked for the start");
            Assert.AreEqual(stage, marked[0].index, "...the line that names the method");
            Assert.AreEqual($"Fuse.cs:{line}", marked[0].spans.Last().text);
            Assert.AreEqual(file, marked[0].spans.Last().place.file);
            Assert.AreEqual(line, marked[0].spans.Last().place.line, "a click on the mark opens the start's line");
            StringAssert.StartsWith("PCS0915: Starting `Burn` here keeps `Tend` on one thread", marked[0].spans.Last().tip);
            CollectionAssert.IsEmpty(PurrHints.Contradicted, "nothing the lowering said is contradicted by a schedule with these lines");
        }

        // What Unity's compile leaves after the C# is changed is the hints' file, written again by the analyzer: here
        // it is written as that compile would, and the build that follows a compile is made. (The analyzer's half,
        // that the fixed line has no hint and a moved one has its new line, is the C# front end's own tests'.)
        [Test]
        public void AHintGoesWithItsLineAndMovesWithIt()
        {
            var (line, column) = Written(LinkFile);
            var was = File.ReadAllText(HintsFile);
            var links = was.Split('\n').Single(l => l.Contains("Link.cs\t"));
            StringAssert.Contains($"\t{line}\t{column}\t", links);
            try
            {
                // The line was moved down by three
                File.WriteAllText(HintsFile, was.Replace(links, links.Replace($"\t{line}\t{column}\t", $"\t{line + 3}\t{column}\t")));
                Built("the game builds after the line moved");
                var moved = InConsole(out var entries);
                Assert.AreEqual(1, moved.Length, "one entry, and none left at the line it was at:\n" + string.Join("\n", moved));
                StringAssert.StartsWith($"{LinkFile}({line + 3},{column}): {Said}: ", moved[0]);
                if (entries != null) Assert.AreEqual(line + 3, entries[0].line);
                Assert.AreEqual(line + 3, Held.Single().line);
                // The line was fixed: the compile writes no hint of it
                File.WriteAllText(HintsFile, was.Replace(links + "\n", ""));
                Built("the game builds after the line was fixed");
                CollectionAssert.IsEmpty(Held);
                CollectionAssert.IsEmpty(InConsole(out _), "the entry went with the line's fix");
            }
            finally
            {
                File.WriteAllText(HintsFile, was);
            }
            Built("the game builds as it was");
            Assert.AreEqual(1, InConsole(out _).Length);
            StringAssert.StartsWith($"{LinkFile}({line},{column}): {Said}: ", InConsole(out _)[0]);
        }

        // A hint the C# alone decided ("this keeps the method on one thread") about a method the schedule runs across
        // threads is the lowering's mistake, not the game's: a warning that says so and asks for a report, once.
        // The lowering makes none in this game, so one is written into the hints' file here.
        [Test]
        public void AHintTheScheduleContradictsIsSaidOnceAsTheLoweringsMistake()
        {
            var was = File.ReadAllText(HintsFile);
            var heard = new List<string>();
            Application.LogCallback hear = (text, _, type) =>
            {
                if (type == LogType.Warning && text.Contains("PCS0906")) heard.Add(text);
            };
            Application.logMessageReceived += hear;
            try
            {
                // (a C# file by its whole path, as Unity's compile names it to the analyzer)
                var mover = Path.Combine(Project, "Assets/Game/Mover.cs").Replace('\\', '/');
                var line = string.Join("\t", "says", "PCS0906", mover, "14", "13", "Identities.Mover_Move", "", "`Move` changes another entity, which keeps it on one thread");
                File.WriteAllText(HintsFile, was + line + "\n");
                Built("the game builds");
                Assert.AreEqual(1, PurrHints.Contradicted.Count, string.Join("\n", PurrHints.Contradicted));
                StringAssert.Contains("PCS0906 says `Identities.Mover.Move` is kept on one thread, but the schedule says `Identities.Mover.Move (per entity): across threads", PurrHints.Contradicted[0]);
                Assert.AreEqual(1, heard.Count, "the Console is told:\n" + string.Join("\n", heard));
                StringAssert.IsMatch(@"^purr: Assets/Game/Mover\.cs\(14,13\): PCS0906 says ", heard[0]);
                StringAssert.Contains("not in your code", heard[0]);
                StringAssert.Contains("Report it with this message", heard[0]);
                Assert.IsFalse(PurrHints.Held.Any(h => h.id == "PCS0906"), "it is no hint of the game's");
                // The next build finds the same and says nothing again
                Built("the game builds again");
                Assert.AreEqual(1, heard.Count, "it is said once");
            }
            finally
            {
                Application.logMessageReceived -= hear;
                File.WriteAllText(HintsFile, was);
            }
            Built("the game builds as it was");
            CollectionAssert.IsEmpty(PurrHints.Contradicted);
        }
    }
}
