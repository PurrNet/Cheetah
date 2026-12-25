// Play entered again and again with the domain kept (Project Settings > Editor > Enter Play Mode Settings: no domain
// reload, with and without the scene's): each Play is a match of its own from its first tick, of the game as the
// last build left it, and nothing of the Play before stays. The match is played as the players' test plays it
// (Assets/Record/MatchRecord.cs) and written down tick by tick; two Plays of one build write the same lines, and a
// Play after the game changed writes that game's.
//
// An EditMode test, because it is the editor that enters and leaves Play here, as its Play button does: the
// package's own hooks make the runner (nothing is called by hand), and the editor's build is asked before each Play
// as Play asks it.

using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Identities.EditorTests
{
    public class PlayAgainTests
    {
        const string Scene = "Assets/Scenes/Arena.unity";
        const string Handler = "Assets/Game/Spawning.purr";
        const string Broken = "Assets/Game/Broken.purr";

        static string Project => PurrSettings.ProjectFolder;

        // A match as its record has it: each tick's lines, by the tick
        internal static Dictionary<uint, string> Ticks(string path)
        {
            var ticks = new Dictionary<uint, string>();
            uint now = 0;
            foreach (var line in File.ReadAllText(path).Split('\n'))
            {
                var tick = Regex.Match(line, @"^tick (\d+) [0-9a-f]{16}$");
                if (tick.Success)
                {
                    now = uint.Parse(tick.Groups[1].Value);
                    ticks[now] = line;
                }
                else if (now > 0 && line.StartsWith("  ", StringComparison.Ordinal)) ticks[now] += "\n" + line;
            }
            return ticks;
        }

        // The first tick two matches differ at, from the first both have: 0 where they are one match
        internal static uint Differs(Dictionary<uint, string> a, Dictionary<uint, string> b, out string how)
        {
            how = null;
            var from = Math.Max(a.Keys.Min(), b.Keys.Min());
            for (var tick = from; tick <= MatchRecord.LastTick; tick++)
            {
                a.TryGetValue(tick, out var ours);
                b.TryGetValue(tick, out var theirs);
                if (ours == theirs && ours != null) continue;
                how = $"tick {tick}:\n{ours ?? "(none)"}\nagainst\n{theirs ?? "(none)"}";
                return tick;
            }
            return 0;
        }

        static void Build(string what)
        {
            Assert.IsTrue(PurrBuild.Now(), $"{what}, the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        }

        [UnityTest]
        public IEnumerator EachPlayIsAMatchOfItsOwnOfTheNewestBuildWithTheDomainKept()
        {
            var hadOptions = EditorSettings.enterPlayModeOptionsEnabled;
            var hadWhich = EditorSettings.enterPlayModeOptions;
            var handler = Path.Combine(Project, Handler);
            var written = File.ReadAllText(handler);
            var broken = Path.Combine(Project, Broken);
            var matches = new List<Dictionary<uint, string>>();
            // Each Play: what is done before it, what the editor keeps as it starts, and which game it is of (0: the
            // project's own; 1: the one whose ball flies twice as fast)
            var kept = EnterPlayModeOptions.DisableDomainReload | EnterPlayModeOptions.DisableSceneReload;
            var plays = new (string name, Action before, EnterPlayModeOptions options, int game)[]
            {
                ("the first Play", () => Build("as the project is"), kept, 0),
                ("the second Play", null, kept, 0),
                ("the third Play", null, kept, 0),
                ("a Play after the game changed and was built", () =>
                {
                    // The ball flies twice as fast: another game, of the same types
                    StringAssert.Contains("velocity = launched.velocity }", written);
                    File.WriteAllText(handler, written.Replace("velocity = launched.velocity }", "velocity = launched.velocity * 2 }"));
                    Build("with the handler changed");
                }, kept, 1),
                ("a Play after a build that failed, and the one that fixed it", () =>
                {
                    File.WriteAllText(broken, "// A file with an error on its third line\n\nsingleton Broken { nope n; }\n");
                    // Its error is the Console's, which this test doesn't ask about (BuildTests does): once Play
                    // was entered and left, the test runner no longer hears a log it was told to expect
                    LogAssert.ignoreFailingMessages = true;
                    Assert.IsFalse(PurrBuild.Now(), "a game with an error doesn't build");
                    LogAssert.ignoreFailingMessages = false;
                    var error = PurrBuild.Messages.FirstOrDefault(m => m.error);
                    Assert.AreEqual(Broken, error.file, error.text);
                    Assert.IsTrue(PurrBuild.HasErrors);
                    File.Delete(broken);
                    File.Delete(broken + ".meta");
                    Build("with the error gone");
                }, kept, 1),
                ("a Play after the game was put back", () =>
                {
                    File.WriteAllText(handler, written);
                    Build("with the handler as it was");
                }, kept, 0),
                ("a Play with the domain kept and the scene loaded again", null, EnterPlayModeOptions.DisableDomainReload, 0),
                ("another of them", null, EnterPlayModeOptions.DisableDomainReload, 0),
            };
            try
            {
                EditorSceneManager.OpenScene(Scene, OpenSceneMode.Single);
                EditorSettings.enterPlayModeOptionsEnabled = true;
                for (var play = 0; play < plays.Length; play++)
                {
                    var (name, before, options, game) = plays[play];
                    before?.Invoke();
                    EditorSettings.enterPlayModeOptions = options;
                    Seen.Reset(); // The game's own statics are the game's to start over, as any project's are with the domain kept
                    Assert.IsFalse(Application.isPlaying);
                    Assert.IsNull(PurrRunner.current, $"{name}: no runner of the last Play is left before it");
                    yield return new EnterPlayMode();
                    Assert.IsTrue(Application.isPlaying, $"{name} began");
                    var path = Path.Combine(Project, "Library", "PurrMatch", $"play-{play}.txt");
                    if (File.Exists(path)) File.Delete(path); // (File.Delete alone throws where the folder isn't there yet: a project's first run)
                    var record = new GameObject("Match record").AddComponent<MatchRecord>();
                    record.path = path;
                    var started = EditorApplication.timeSinceStartup;
                    while (!record.Done)
                    {
                        if (EditorApplication.timeSinceStartup - started > 150) Assert.Fail($"{name}: the match record didn't end");
                        yield return null;
                    }
                    Assert.IsNull(record.Failed, $"{name}: {record.Failed}");
                    // A match of its own: it was paused before its first command's tick, which one left running from
                    // the Play before would be long past
                    Assert.Less(record.PausedAt, MatchRecord.FirstCommand, name);
                    var runner = PurrRunner.current;
                    Assert.IsNotNull(runner, $"{name}: the scene got a runner, as Play gives it one");
                    Assert.AreEqual(1, SceneObjects.All<PurrRunner>(inactive: true).Length, $"{name}: one runner, and none of the last Play");
                    yield return new ExitPlayMode();
                    Assert.IsFalse(Application.isPlaying, $"{name} ended");
                    Assert.IsNull(PurrRunner.current, $"{name}: its runner went with it");
                    Assert.IsFalse(SceneObjects.All<PurrEntity>(inactive: true).Any(view => view.showing),
                        $"{name}: no object of the scene shows an entity once it ended");
                    var match = Ticks(path);
                    Assert.IsTrue(match.ContainsKey(MatchRecord.LastTick), $"{name} wrote the match to its last tick");
                    matches.Add(match);
                    for (var earlier = 0; earlier < play; earlier++)
                    {
                        // One game, one match, whatever was played between; another game, another match, which is
                        // the same until the first shot's ball flies
                        var differs = Differs(matches[earlier], match, out var how);
                        if (plays[earlier].game == game) Assert.AreEqual(0u, differs, $"{name} is the same match as {plays[earlier].name}, and differs at {how}");
                        else Assert.Greater(differs, MatchRecord.FirstCommand, $"{name} is of the game as it was built last, another than {plays[earlier].name} was of: its ball flies otherwise from the first shot on");
                    }
                }
            }
            finally
            {
                LogAssert.ignoreFailingMessages = false;
                File.WriteAllText(handler, written);
                File.Delete(broken);
                File.Delete(broken + ".meta");
                EditorSettings.enterPlayModeOptions = hadWhich;
                EditorSettings.enterPlayModeOptionsEnabled = hadOptions;
            }
            Build("with the project as it was");
        }
    }
}
