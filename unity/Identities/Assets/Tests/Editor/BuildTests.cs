// The editor's half: the project's simulated classes are lowered as Unity compiles them, purr builds the game from
// that with the project's prefabs and scenes, and what purr says needs fixing is said in the Console at the file and
// line it is about: a .purr file's own line, the C# line lowered Purr came from, a prefab and its object.

using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    public class BuildTests
    {
        [Test]
        public void AVirtualPlayerIsOfTheProjectWhoseLibraryItReads()
        {
            var game = Path.GetFullPath("Some Game");
            var player = Path.Combine(game, "Library", "VP", "mppm441a92e1");
            Assert.AreEqual(game, PurrLibrary.ProjectOf(player, new[] { "Unity", "-library-redirect", "../..", "-readonly" }));
            Assert.AreEqual(game, PurrLibrary.ProjectOf(player, new[] { "Unity", "-library-redirect", "../../" }));
            Assert.AreEqual(game, PurrLibrary.ProjectOf(game, new[] { "Unity", "-projectPath", game }));
            Assert.AreEqual(game, PurrLibrary.ProjectOf(game, new[] { "Unity", "-library-redirect" }));
            Assert.IsFalse(PurrLibrary.IsVirtualPlayer);
            Assert.AreEqual(PurrLibrary.OwnFolder, PurrLibrary.ProjectFolder);
        }

        static string Project => PurrSettings.ProjectFolder;

        [Test]
        public void TheGamesClassesAreLoweredAsUnityCompilesThem()
        {
            var folder = Path.Combine(Project, "Library/Purr/csharp");
            FileAssert.Exists(Path.Combine(folder, "Identities.Game.purr"));
            FileAssert.Exists(Path.Combine(folder, "Identities.Game.identities.json"));
            FileAssert.Exists(Path.Combine(folder, "Identities.Game.purr.map"));
            StringAssert.Contains("component Mover", File.ReadAllText(Path.Combine(folder, "Identities.Game.purr")));
            // Every assembly that references the API was looked at: none is left for a compile to be asked again
            CollectionAssert.IsEmpty(PurrCSharp.TakeKept());
        }

        // An assembly that's gone (its scripts moved into an .asmdef's folder, so Assembly-CSharp has none and isn't
        // compiled) left its Purr: the build would make its classes again from files that moved. What's there of an
        // assembly with no DLL is taken out before a build, and the game's own assemblies' stays.
        [Test]
        public void TheLoweredPurrOfAnAssemblyThatIsGoneIsTakenOut()
        {
            var folder = Path.Combine(Project, "Library/Purr/csharp");
            // Assembly-CSharp: Unity's own, here with no script (the project's scripts are all under .asmdefs)
            Assert.IsFalse(File.Exists(Path.Combine(Project, "Library/ScriptAssemblies/Assembly-CSharp.dll")),
                "the project has no script outside an .asmdef's folder, which this test needs");
            var left = new[] { "Assembly-CSharp.purr", "Assembly-CSharp.purr.map", "Assembly-CSharp.purr.hints", "Assembly-CSharp.identities.json",
                               "Assembly-CSharp.key", "Gone.Game.none" };
            var game = Directory.GetFiles(folder, "Identities.Game.*").ToDictionary(f => f, File.ReadAllBytes);
            Assert.IsNotEmpty(game);
            try
            {
                foreach (var name in left) File.WriteAllText(Path.Combine(folder, name), "component Moved { }\n");
                PurrCSharp.RemoveGone(); // What each build does first (PurrBuild.Stale, Start)
                foreach (var name in left) FileAssert.DoesNotExist(Path.Combine(folder, name), "what the assembly that's gone left");
                foreach (var file in game) CollectionAssert.AreEqual(file.Value, File.ReadAllBytes(file.Key), $"{file.Key} is the game's, and stays");
            }
            finally
            {
                foreach (var name in left) File.Delete(Path.Combine(folder, name));
            }
        }

        [Test]
        public void TheGameIsBuiltWithItsPrefabAndScene()
        {
            Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            Assert.IsFalse(PurrBuild.HasErrors);
            Assert.IsFalse(PurrBuild.Stale(), "nothing is owed once a build is made");
            FileAssert.Exists(Path.Combine(PurrLibrary.BuildFolder, PurrLibrary.LibraryName));
            var schema = PurrSchema.Parse(File.ReadAllText(Path.Combine(PurrLibrary.BuildFolder, "schema.json")));
            foreach (var name in new[] { "Identities.Mover", "Identities.Spinner", "Identities.Launcher", "Identities.Ball", "Identities.Health", "Identities.Poisoned" })
            {
                Assert.GreaterOrEqual(schema.TypeIndex(name), 0, $"the schema has {name}");
            }
            Assert.GreaterOrEqual(schema.TypeIndex("Identities.Launcher_Fire"), 0, "a [Command] method is a command");
            // The bake: which GameObject shows an entity of the prefab and of the scene
            var map = PurrUnityMap.Load(PurrLibrary.BuildFolder);
            var text = File.ReadAllText(Path.Combine(PurrLibrary.BuildFolder, "unity.json"));
            StringAssert.Contains("Assets/Prefabs/Ball.prefab", text);
            StringAssert.Contains("\"Turner/Tip\"", text);
            Assert.IsNotNull(map);
            // The game's ScriptableObject class is a data type whose rows are its assets, in their GUIDs' order and
            // each named after its asset, whatever order Unity loaded them in
            var blueprints = map.DataOf(typeof(TurretBlueprint).FullName);
            Assert.IsNotNull(blueprints, "the map has the TurretBlueprint class's rows");
            Assert.AreEqual("Identities.TurretBlueprint", blueprints.type);
            var guids = new[] { "Assets/Data/Basic.asset", "Assets/Data/Missile.asset" }.Select(AssetDatabase.AssetPathToGUID).ToArray();
            CollectionAssert.AreEqual(guids.OrderBy(guid => guid, System.StringComparer.Ordinal), blueprints.rows.Select(row => row.guid), "a row for each asset, by GUID");
            CollectionAssert.AreEquivalent(new[] { "Basic", "Missile" }, blueprints.rows.Select(row => row.name));
            foreach (var row in blueprints.rows)
            {
                var path = AssetDatabase.GUIDToAssetPath(row.guid);
                Assert.IsTrue(AssetDatabase.TryGetGUIDAndLocalFileIdentifier(AssetDatabase.LoadAssetAtPath<TurretBlueprint>(path), out _, out long file) && file == row.file, $"{path}'s row names its object in the file");
            }
            Assert.GreaterOrEqual(schema.TypeIndex("Identities.Builder_Pick"), 0, "a command that takes an asset is a command");
        }

        // purr reads the project's physics settings, layers, input axes, list of scenes and NavMesh areas, which Unity says
        // no import of: Play would go on with the game made of the old ones, and a player build have the new
        [Test]
        public void AChangedProjectSettingOwesABuild([Values("DynamicsManager", "Physics2DSettings", "TagManager", "InputManager", "EditorBuildSettings", "NavMeshAreas")] string name)
        {
            Assert.IsTrue(PurrBuild.Now(), string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            Assert.IsFalse(PurrBuild.Stale(), "nothing is owed once a build is made");
            var path = Path.Combine(Project, "ProjectSettings", name + ".asset");
            var before = File.ReadAllBytes(path);
            try
            {
                File.AppendAllText(path, "\n");
                Assert.IsTrue(PurrBuild.Stale(), $"{name} is another, which the game is made of");
            }
            finally
            {
                File.WriteAllBytes(path, before);
            }
            Assert.IsFalse(PurrBuild.Stale(), "the game is of the settings as they are again");
        }

        // A model, terrain or AnimatorController the last build took the mesh or states of, saved again, is the game's;
        // any other is nothing to purr, however many a project imports
        [Test]
        public void AnAssetTheGameTookAMeshOfOwesABuildAndAnotherDoesNot()
        {
            var wanted = Path.Combine(PurrLibrary.BuildFolder, "meshes", "wanted.txt");
            var before = File.Exists(wanted) ? File.ReadAllBytes(wanted) : null;
            const string used = "Assets/UsedRamp.obj", other = "Assets/OtherRamp.obj";
            try
            {
                foreach (var path in new[] { used, other })
                {
                    File.WriteAllText(Path.Combine(Project, path), "o Ramp\nv 0 0 0\nv 4 0 0\nv 4 1 4\nv 0 1 4\nf 1 4 3 2\n");
                    AssetDatabase.ImportAsset(path);
                }
                Directory.CreateDirectory(Path.GetDirectoryName(wanted));
                File.WriteAllText(wanted, AssetDatabase.AssetPathToGUID(used) + " -2432090755550338912\n");
                Assert.IsTrue(PurrChanges.Matters(new[] { other, used }, true), "the model a collider of the game has");
                Assert.IsFalse(PurrChanges.Matters(new[] { other }, true), "a model the game has nothing of");
                Assert.IsTrue(PurrChanges.Matters(new[] { "Assets/Ice.physicMaterial" }, true), "a physics material");
                Assert.IsTrue(PurrChanges.Matters(new[] { "Packages/com.studio.props/Ice.physicMaterial" }, true), "a package's");
                Assert.IsTrue(PurrChanges.Matters(new[] { "Packages/com.studio.props/Crate.prefab" }, false), "a package's prefab");
                Assert.IsFalse(PurrChanges.Matters(new[] { "Packages/com.studio.props/Demo.unity", "Packages/com.studio.props/Demo.asset" }, false), "a package's own scene or data");
                Assert.IsFalse(PurrChanges.Matters(new[] { "Packages/dev.purrnet.cheetah.generated/Made.prefab" }, true), "what a build writes");
            }
            finally
            {
                if (before == null) File.Delete(wanted);
                else File.WriteAllBytes(wanted, before);
                AssetDatabase.DeleteAsset(used);
                AssetDatabase.DeleteAsset(other);
            }
        }

        [Test]
        public void AnErrorInAPurrFileIsSaidAtItsLine()
        {
            var path = Path.Combine(Project, "Assets/Game/Broken.purr");
            try
            {
                File.WriteAllText(path, "// A file with an error on its third line\n\nsingleton Broken { nope n; }\n");
                // The Console is told, as an error
                LogAssert.Expect(LogType.Error, new Regex(@"^purr: Assets/Game/Broken\.purr:3:\d+: error: .*nope"));
                Assert.IsFalse(PurrBuild.Now(), "a game with an error doesn't build");
                Assert.IsTrue(PurrBuild.HasErrors);
                var error = PurrBuild.Messages.FirstOrDefault(m => m.error);
                Assert.AreEqual("Assets/Game/Broken.purr", error.file, error.text);
                Assert.AreEqual(3, error.line, error.text);
                StringAssert.Contains("nope", error.text);
            }
            finally
            {
                File.Delete(path);
                File.Delete(path + ".meta");
            }
            Assert.IsTrue(PurrBuild.Now(), "fixed, it builds again: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            Assert.IsFalse(PurrBuild.HasErrors);
        }

        // A Console set to clear itself as Unity compiles (its Clear menu's Clear on Recompile) loses the warnings the
        // last build said as each compile begins, though they still hold, and a compile that writes the same Purr
        // again starts no build to say them: each is said again, once, when the compile has ended or the scripts have
        // loaded. The build's errors the clear leaves, as it leaves a C# error, and they are not said a second time.
        // Where the Console keeps its entries nothing is said again. The flag is the editor user's own preference:
        // set for this test alone, and put back whatever happens.
        [Test, Timeout(900000)]
        public void WhatTheBuildSaidIsSaidAgainOnceWhereUnitysCompileClearedIt()
        {
            const System.Reflection.BindingFlags any = System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.Instance |
                                                       System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic;
            var editor = typeof(EditorWindow).Assembly;
            var flags = editor.GetType("UnityEditor.LogEntries")?.GetProperty("consoleFlags", any);
            var clearAll = editor.GetType("UnityEditor.LogEntries")?.GetMethod("Clear", any);
            var compileClears = editor.GetType("UnityEditor.ConsoleWindow")?.GetMethod("ClearConsoleOnRecompile", any);
            var named = editor.GetType("UnityEditor.ConsoleWindow+ConsoleFlags");
            if (flags == null || !flags.CanWrite || clearAll == null || compileClears == null || named == null || !System.Enum.IsDefined(named, "ClearOnRecompile") || HintTests.Console() == null)
                Assert.Ignore($"Unity {Application.unityVersion} has not the Console's flags, its Clear or its clear at a compile's start as they are read here (internal): {HintTests.Unreadable}");
            var clearOnRecompile = System.Convert.ToInt32(System.Enum.Parse(named, "ClearOnRecompile"));
            var had = System.Convert.ToInt32(flags.GetValue(null));

            const string warned = "Assets/Game/Warned.purr", broken = "Assets/Game/Broken.purr";
            List<HintTests.Entry> Of(string file) => HintTests.Console().Where(e => e.message.StartsWith($"purr: {file}:", System.StringComparison.Ordinal)).ToList();
            string Said() => string.Join("\n", PurrBuild.Messages.Select(m => m.text));
            // As Unity does when a compile of its own begins: its clear, then the event the package hears
            void CompileBegins()
            {
                compileClears.Invoke(null, null);
                PurrHints.CompileBegan(null);
                PurrBuild.CompileBegan();
            }
            // ...and as the compile's end and the scripts' load after it do
            void CompileEnds()
            {
                PurrHints.Built(false);
                PurrBuild.SayAgain();
            }

            try
            {
                var builds = false;
                try
                {
                    // A warning: the game builds, and the Console has it at its line
                    File.WriteAllText(Path.Combine(Project, warned), "// A file with a warning on its fifth line\n\nint Warned(int x)\n{\n    var unused = x * 2;\n    return x;\n}\n");
                    Assert.IsTrue(PurrBuild.Now(), "a game with a warning builds: " + Said());
                    var warning = Of(warned);
                    Assert.AreEqual(1, warning.Count, "the warning is in the Console once: " + Said());
                    StringAssert.Contains("warning: local 'unused' is never used", warning[0].message);
                    Assert.AreEqual(5, warning[0].line);

                    // A Console that keeps its entries through a compile: nothing is cleared, and nothing said again
                    flags.SetValue(null, had & ~clearOnRecompile);
                    CompileBegins();
                    CompileEnds();
                    Assert.AreEqual(1, Of(warned).Count, "the entry stayed, and wasn't said again");

                    // One that clears itself: Unity's call takes the entry, and the compile's end says it again, once
                    flags.SetValue(null, had | clearOnRecompile);
                    CompileBegins();
                    Assert.AreEqual(0, Of(warned).Count, "Unity cleared the Console as its compile began, what the build said with the rest");
                    CompileEnds();
                    var again = Of(warned);
                    Assert.AreEqual(1, again.Count, "the warning is said again, once");
                    Assert.AreEqual(warning[0].message, again[0].message, "in the words it was first said in");
                    Assert.AreEqual(warning[0].file, again[0].file);
                    Assert.AreEqual(warning[0].line, again[0].line, "a double click opens the line still");
                    Assert.AreEqual(warning[0].column, again[0].column);
                    Assert.AreEqual(warning[0].mode, again[0].mode, "as a warning of the same kind");
                    CompileEnds(); // The scripts' load after the compile's end says nothing more
                    Assert.AreEqual(1, Of(warned).Count, "...and no more by the scripts' load after it");

                    // An error: the build fails, and says the warning with it. Unity's clear leaves the error's entry,
                    // as it leaves a C# error's, and takes the warning's: the warning alone is said again
                    File.WriteAllText(Path.Combine(Project, broken), "// A file with an error on its third line\n\nsingleton Broken { nope n; }\n");
                    LogAssert.Expect(LogType.Error, new Regex(@"^purr: Assets/Game/Broken\.purr:3:\d+: error: .*nope"));
                    Assert.IsFalse(PurrBuild.Now(), "a game with an error doesn't build");
                    var error = Of(broken);
                    Assert.AreEqual(1, error.Count, "the error is in the Console once");
                    Assert.AreEqual(3, error[0].line);
                    Assert.AreEqual(1, Of(warned).Count, "...and the warning with it, once: " + Said());
                    flags.SetValue(null, had | clearOnRecompile);
                    CompileBegins();
                    Assert.AreEqual(1, Of(broken).Count, "Unity's clear leaves an error's entry, as it leaves a C# error's");
                    Assert.AreEqual(0, Of(warned).Count, "...and takes the warning's");
                    Assert.IsTrue(PurrBuild.HasErrors);
                    CompileEnds(); // No error is logged here: the test expects one, and a second would fail it
                    var kept = Of(broken);
                    Assert.AreEqual(1, kept.Count, "the error is there once still: nothing says it a second time");
                    Assert.AreEqual(error[0].message, kept[0].message);
                    Assert.AreEqual(error[0].line, kept[0].line);
                    Assert.AreEqual(1, Of(warned).Count, "the warning is said again, once");
                    Assert.AreEqual(1, PurrBuild.Messages.Count(m => m.error), "what the build said is as it was: the error once");
                    Assert.AreEqual(1, PurrBuild.Messages.Count(m => !m.error && m.text.Contains("local 'unused' is never used")), "...and the warning once");

                    // The developer's own Clear, on a Console that keeps its entries through a compile: the warning
                    // stays cleared, as it did, until the next build or Play
                    flags.SetValue(null, had & ~clearOnRecompile);
                    clearAll.Invoke(null, null);
                    Assert.AreEqual(0, Of(warned).Count, "the Console's Clear takes the warning");
                    Assert.AreEqual(1, Of(broken).Count, "...and leaves the error");
                    CompileBegins();
                    CompileEnds();
                    Assert.AreEqual(0, Of(warned).Count, "what the developer cleared isn't said again by a compile");
                    Assert.AreEqual(1, Of(broken).Count);
                }
                finally
                {
                    // Without the two files, whatever happened above: the tests after this find the game built
                    foreach (var file in new[] { warned, broken })
                    {
                        File.Delete(Path.Combine(Project, file));
                        File.Delete(Path.Combine(Project, file) + ".meta");
                    }
                    builds = PurrBuild.Now();
                }
                Assert.IsTrue(builds, "without them, it builds again: " + Said());
                Assert.IsFalse(PurrBuild.HasErrors);
                // A build that said nothing: a compile's clear brings nothing back
                flags.SetValue(null, had | clearOnRecompile);
                CompileBegins();
                CompileEnds();
                Assert.AreEqual(0, Of(warned).Count + Of(broken).Count, "nothing is said of a build that said nothing");
            }
            finally
            {
                try
                {
                    // The thread hints, which the Clear above took with the rest, in the Console again as the tests
                    // after this one find them: a compile's clear says each again
                    flags.SetValue(null, had | clearOnRecompile);
                    CompileBegins();
                    CompileEnds();
                }
                finally
                {
                    // The Console's flags as this editor's user has them, whatever happened above
                    flags.SetValue(null, had);
                }
            }
        }

        [Test]
        public void ALineOfLoweredPurrIsLinkedToTheCSharpItCameFrom()
        {
            // The map the lowering wrote beside the Purr: a line each, the Purr line, the C# file, its line and column
            var lowered = "Library/Purr/csharp/Identities.Game.purr";
            var entries = File.ReadAllLines(Path.Combine(Project, lowered + ".map")).Select(l => l.Split('\t')).Where(p => p.Length == 4).ToArray();
            Assert.Greater(entries.Length, 5, "the lowering wrote where its lines came from");
            // ...by its path in the project, so a project moved to another folder, whose Library Unity keeps, says it right
            Assert.IsEmpty(entries.Where(p => p[1].Length > 0 && !p[1].StartsWith("Assets/", System.StringComparison.Ordinal)).Select(p => p[1]).Distinct(),
                "a file of the project is named from its folder");
            var hinted = File.ReadAllLines(Path.Combine(Project, lowered + ".hints")).Select(l => l.Split('\t')[2]).Distinct();
            Assert.IsEmpty(hinted.Where(p => !p.StartsWith("Assets/", System.StringComparison.Ordinal)), "...and in the hints");
            // The game's own code ends where an entry names no file: what follows (the functions the lowering writes
            // once for every call, its declarations) no C# wrote
            var mapped = new HashSet<int>(entries.Select(p => int.Parse(p[0])));
            var end = entries.Where(p => p[1].Length == 0).Select(p => int.Parse(p[0])).ToArray();
            Assert.AreEqual(1, end.Length, "one entry names no file, the first line after the game's own code");
            Assert.AreEqual(end[0], mapped.Max(), "...and none is after it");
            // As the Console links a line of that file (PurrRunner.FindSource): one the map has, and one of the game's
            // code that has no entry of its own, which is at the nearest before it
            var inMover = entries.First(p => p[1].Replace('\\', '/').EndsWith("Assets/Game/Mover.cs"));
            var beforeGap = entries.Where(p => p[1].Length > 0).OrderBy(p => int.Parse(p[0]))
                .Last(p => !mapped.Contains(int.Parse(p[0]) + 1) && int.Parse(p[0]) + 1 < end[0]);
            foreach (var (entry, line) in new[] { (inMover, int.Parse(inMover[0])), (beforeGap, int.Parse(beforeGap[0]) + 1) })
            {
                Assert.IsTrue(PurrBuild.SourceOf(lowered, line, out var file, out var at), $"{lowered}:{line}");
                StringAssert.EndsWith(file, entry[1].Replace('\\', '/'));
                StringAssert.StartsWith("Assets/Game/", file, "the C# file by its path in the project");
                StringAssert.EndsWith(".cs", file);
                Assert.AreEqual(int.Parse(entry[2]), at);
            }
            // ...and past the game's code, in what the lowering wrote of its own, there is none: no C# line wrote it,
            // and the last one before it is not where it is
            Assert.IsFalse(PurrBuild.SourceOf(lowered, end[0] + 1000, out _, out _));
            // Nor in a text purr made, which no file has
            Assert.IsFalse(PurrBuild.SourceOf("<purr-embed-events>", 7, out _, out _));
        }

        // What purr says of a build comes as one JSON object a line
        [Test]
        public void WhatPurrSaysIsReadFromItsMessages()
        {
            var root = Project.Replace('\\', '/');
            var heard = new PurrOutput();
            heard.Line("{\"event\":\"progress\",\"step\":\"compiling C/C++\",\"detail\":\"game.c\",\"done\":3,\"of\":12}");
            Assert.AreEqual("compiling C/C++ 3/12: game.c", heard.Progress.Step);
            Assert.AreEqual(0.25f, heard.Progress.Fraction);
            heard.Line("{\"event\":\"message\",\"severity\":\"error\",\"file\":\"" + root + "/Assets/Game/Mover.cs\",\"line\":12,\"column\":5," +
                "\"purr\":{\"file\":\"" + root + "/Library/Purr/csharp/Identities.Game.purr\",\"line\":40,\"column\":9}," +
                "\"text\":\"can't add \\\"é\\\" to int\",\"notes\":[\"a note\"],\"shown\":\"Assets/Game/Mover.cs(12,5): error: can't add \\\"é\\\" to int\\n      = note: a note\"}");
            heard.Line("{\"event\":\"message\",\"severity\":\"warning\",\"text\":\"no file\",\"shown\":\"purr: warning: no file\"}");
            heard.Line("{\"event\":\"message\",\"severity\":\"info\",\"text\":\"built the game\",\"shown\":\"purr: built the game\"}");
            heard.Line("{\"event\":\"message\",\"severity\":\"err"); // Cut short
            heard.Line("{\"event\":\"end\",\"result\":1,\"reads\":[{\"file\":\"C:/Shared/Combat\",\"kinds\":\"purr.packages .purr .h\"}," +
                "{\"file\":\"C:/Shared/Art/\",\"kinds\":\"\"},{\"file\":\"C:/Shared/one.txt\"},{\"file\":\"C:/Shared/Props\",\"kinds\":\".prefab .unity .meta\"}]}");
            Assert.AreEqual(4, heard.Reads.Length);
            CollectionAssert.AreEqual(new[] { false, false, false, true }, heard.Reads.Select(read => read.Assets), "a folder of Unity's assets is the one whose scenes are read");
            var (folder, all, one) = (heard.Reads[0], heard.Reads[1], heard.Reads[2]);
            Assert.IsTrue(folder.Has("C:/Shared/Combat/deep/Damage.h") && folder.Has("c:/shared/combat/purr.packages"));
            Assert.IsFalse(folder.Has("C:/Shared/Combat/notes.md") || folder.Has("C:/Shared/Combat2/Damage.h") || folder.Has("C:/Shared/Combat"));
            Assert.IsTrue(all.Has("C:/Shared/Art/sky.png") && one.Has("C:/Shared/one.txt"));
            Assert.IsFalse(one.Has("C:/Shared/one.txt.bak"));
            Assert.AreEqual(2, heard.messages.Count, "what needs fixing, and nothing else");
            var (error, warning) = (heard.messages[0], heard.messages[1]);
            Assert.IsTrue(error.Error);
            Assert.AreEqual("Assets/Game/Mover.cs", error.ProjectFile);
            Assert.AreEqual((12, 5), (error.line, error.column), "the C# line, whatever the Purr's was");
            Assert.AreEqual("can't add \"é\" to int", error.text);
            Assert.IsFalse(warning.Error);
            Assert.IsNull(warning.ProjectFile);
            Assert.AreEqual("Assets/Game/Mover.cs(12,5): error: can't add \"é\" to int\n      = note: a note", heard.Text(false));

            // Kept through a script reload
            var kept = PurrSaid.Kept(PurrSaid.Keep(heard.messages));
            Assert.AreEqual(2, kept.Count);
            Assert.AreEqual((error.shown, error.file, error.line, error.column, error.severity), (kept[0].shown, kept[0].file, kept[0].line, kept[0].column, kept[0].severity));

            // One that failed always has an error: its own, or else what ended it
            heard.Ended("the build", 1);
            Assert.AreEqual(2, heard.messages.Count);
            heard = new PurrOutput();
            heard.Line("Assertion failed: x");
            heard.Ended("the build", 3);
            Assert.AreEqual("purr: error: the build failed with exit code 3:\nAssertion failed: x", heard.Text(false));
        }

        // A process's reader has lines for the editor after it has quit too, when a call of Unity's JsonUtility crashes it: the
        // thread a line comes on only keeps it, and it's read once the main thread asks
        [Test]
        public void ALineOfPurrsIsReadByWhoAsksForItAndNotByTheThreadItComesOn()
        {
            var heard = new PurrOutput();
            var reader = new System.Threading.Thread(() =>
            {
                heard.Line("{\"event\":\"progress\",\"step\":\"linking\"}");
                heard.Line("{\"event\":\"message\",\"severity\":\"error\",\"text\":\"no such file\",\"shown\":\"purr: error: no such file\"}");
                heard.Line("Assertion failed: x");
            });
            reader.Start();
            reader.Join();
            Assert.AreEqual(3, heard.Unread, "the lines as they came");
            Assert.IsTrue(heard.Failed);
            Assert.AreEqual(0, heard.Unread);
            Assert.AreEqual("linking", heard.Progress.step);
            Assert.AreEqual("purr: error: no such file", heard.Text(false));
        }

        [Test]
        public void ABakeErrorIsSaidAtItsPrefabAndNamesItsObject()
        {
            // A prefab the bake refuses: two of one simulated class on an object. Unity adds no second one now (the
            // class is [DisallowMultipleComponent], written into the game's assembly as it compiled), so the prefab is
            // one made before that: the second is written into its text, as an older project's prefab has it
            const string path = "Assets/Twice.prefab";
            var root = new GameObject("Twice");
            var head = new GameObject("Head");
            head.transform.SetParent(root.transform, false);
            Assert.IsNotNull(head.AddComponent<Health>());
            LogAssert.ignoreFailingMessages = true; // Unity says its refusal in its own words, which differ by version
            var again = head.AddComponent<Health>();
            LogAssert.ignoreFailingMessages = false;
            Assert.IsTrue(again == null, "a second Health on one object is refused");
            try
            {
                PrefabUtility.SaveAsPrefabAsset(root, path);
                Twice(path);
                LogAssert.Expect(LogType.Error, new Regex(@"^purr: Assets/Twice\.prefab: error: Head \(""Head""\) has two"));
                Assert.IsFalse(PurrBuild.Now(), "a prefab the bake refuses fails the build");
                var error = PurrBuild.Messages.FirstOrDefault(m => m.error);
                Assert.AreEqual(path, error.file, error.text);
                StringAssert.Contains("Head (\"Head\")", error.text);
                StringAssert.Contains("two", error.text);
            }
            finally
            {
                Object.DestroyImmediate(root);
                AssetDatabase.DeleteAsset(path);
            }
            Assert.IsTrue(PurrBuild.Now(), "without it, it builds again: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        }

        // Writes the prefab's one script a second time into its text, on the same object, and has Unity read it again
        static void Twice(string path)
        {
            const string second = "4242424242424242";
            var file = Path.Combine(Project, path);
            var text = File.ReadAllText(file).Replace("\r\n", "\n");
            var script = Regex.Match(text, @"^--- !u!114 &(\d+)$", RegexOptions.Multiline);
            Assert.IsTrue(script.Success && !script.NextMatch().Success, "the prefab's text has its one script:\n" + text);
            Assert.IsFalse(text.Contains(second));
            var id = script.Groups[1].Value;
            var end = text.IndexOf("\n--- ", script.Index + 1, System.StringComparison.Ordinal);
            var document = end < 0 ? text.Substring(script.Index) : text.Substring(script.Index, end + 1 - script.Index);
            if (!document.EndsWith("\n")) document += "\n";
            var listed = $"  - component: {{fileID: {id}}}\n";
            StringAssert.Contains(listed, text, "the object lists its script");
            text = text.Replace(listed, listed + $"  - component: {{fileID: {second}}}\n");
            if (!text.EndsWith("\n")) text += "\n";
            File.WriteAllText(file, text + document.Replace($"&{id}\n", $"&{second}\n"));
            LogAssert.ignoreFailingMessages = true; // Whatever this Unity says of such a prefab as it reads it
            AssetDatabase.ImportAsset(path, ImportAssetOptions.ForceUpdate);
            LogAssert.ignoreFailingMessages = false;
        }

        // The package's post-processor ran on the game's assembly as Unity compiled it, and on none of the package's
        [Test]
        public void ThePostProcessorWroteIntoTheGamesAssembly()
        {
            var game = typeof(Health).Assembly;
            var woven = game.GetType("PurrNet.Cheetah.Woven.Identities");
            Assert.IsNotNull(woven, "the game's assembly has what tells the runtime of its classes as it loads");
            var register = woven.GetMethod("Register", System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Public);
            Assert.IsNotNull(register);
            var loads = (RuntimeInitializeOnLoadMethodAttribute)register.GetCustomAttributes(typeof(RuntimeInitializeOnLoadMethodAttribute), false).Single();
            Assert.AreEqual(RuntimeInitializeLoadType.SubsystemRegistration, loads.loadType);
            Assert.IsTrue(typeof(Health).IsDefined(typeof(DisallowMultipleComponent), false));
            Assert.IsTrue(typeof(Poisoned).GetCustomAttributes(typeof(RequireComponent), false).Cast<RequireComponent>().Any(r => r.m_Type0 == typeof(Health)));
            Assert.IsNull(typeof(PurrNet.Cheetah.SimulatedIdentity).Assembly.GetType("PurrNet.Cheetah.Woven.Identities"), "the package's own assemblies are left as compiled");
            Assert.IsNull(typeof(PurrRunner).Assembly.GetType("PurrNet.Cheetah.Woven.Identities"));
        }

        [Test]
        public void ThePurrCommandIsFoundByTheEnvironmentFirst()
        {
            var named = System.Environment.GetEnvironmentVariable(PurrSettings.CommandVariable);
            Assert.IsFalse(string.IsNullOrEmpty(named), "the test run names its purr in " + PurrSettings.CommandVariable);
            var found = PurrSettings.Find(out var where);
            Assert.AreEqual(Path.GetFullPath(named), found);
            StringAssert.Contains(PurrSettings.CommandVariable, where);
            // Which way this Unity's Console takes purr's messages, for the run's report
            Debug.Log($"[measured] Console entries of purr's messages, Unity {Application.unityVersion}: " +
                      (PurrBuild.LocatedConsole ? "as compiler messages, at their file and line" : "as ordinary logs (this Unity has no LogCompilerMessage of the known shape)"));
        }
    }
}
