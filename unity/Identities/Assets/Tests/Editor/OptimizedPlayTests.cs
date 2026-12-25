// The toolbar's Play Optimized: the game is built whole at -O3 beside the ordinary
// build, Play runs that library, and Unity's own Play after it runs the ordinary one. Both play the same match, tick
// by tick, as they are one program.
//
// An EditMode test, because the button is the editor's.

using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    public class OptimizedPlayTests
    {
        // The folder of the library that runs the match: the runner loads a copy (loaded-<n>) beside the build
        static bool Runs(string folder)
        {
            var from = Path.GetFullPath(folder) + Path.DirectorySeparatorChar;
            return Process.GetCurrentProcess().Modules.Cast<ProcessModule>()
                .Any(m => Path.GetFileName(m.FileName).StartsWith("loaded-") && Path.GetFullPath(m.FileName).StartsWith(from, System.StringComparison.OrdinalIgnoreCase));
        }

        static MatchRecord Record(string name, out string path)
        {
            path = Path.Combine(PurrSettings.ProjectFolder, "Library", "PurrMatch", name + ".txt");
            if (File.Exists(path)) File.Delete(path);
            var record = new GameObject("Match record").AddComponent<MatchRecord>();
            record.path = path;
            return record;
        }

        [UnityTest]
        public IEnumerator TheButtonPlaysTheOptimizedGameAndUnitysPlayTheOrdinaryOne()
        {
            var hadOptions = EditorSettings.enterPlayModeOptionsEnabled;
            var hadWhich = EditorSettings.enterPlayModeOptions;
            var matches = new List<Dictionary<uint, string>>();
            try
            {
                EditorSceneManager.OpenScene("Assets/Scenes/Arena.unity", OpenSceneMode.Single);
                EditorSettings.enterPlayModeOptionsEnabled = true;
                EditorSettings.enterPlayModeOptions = EnterPlayModeOptions.DisableDomainReload | EnterPlayModeOptions.DisableSceneReload;
                foreach (var optimized in new[] { true, false })
                {
                    var name = optimized ? "Play Optimized" : "Play";
                    Seen.Reset();
                    if (optimized)
                    {
                        PurrOptimizedPlay.Press();
                        Assert.AreEqual(PurrOptimizedPlay.Step.Preparing, PurrOptimizedPlay.Now);
                        var pressed = EditorApplication.timeSinceStartup;
                        while (!Application.isPlaying) // It enters Play itself
                        {
                            Assert.AreNotEqual(PurrOptimizedPlay.Step.Off, PurrOptimizedPlay.Now, "the optimized build is made");
                            Assert.Less(EditorApplication.timeSinceStartup - pressed, 900, "the optimized build ends");
                            yield return null;
                        }
                    }
                    else yield return new EnterPlayMode();
                    Assert.IsTrue(Application.isPlaying, name);
                    Assert.AreEqual(optimized, PurrOptimizedPlay.Playing, name);
                    var record = Record(optimized ? "optimized" : "ordinary", out var path);
                    var started = EditorApplication.timeSinceStartup;
                    while (!record.Done)
                    {
                        Assert.Less(EditorApplication.timeSinceStartup - started, 150, $"{name}: the match record ends");
                        yield return null;
                    }
                    Assert.IsNull(record.Failed, $"{name}: {record.Failed}");
                    if (Application.platform == RuntimePlatform.WindowsEditor)
                    {
                        Assert.AreEqual(optimized, Runs(PurrOptimizedPlay.Folder), $"{name} runs the library in {PurrOptimizedPlay.Folder}");
                        Assert.AreEqual(!optimized, Runs(PurrLibrary.BuildFolder), $"{name} runs the library in {PurrLibrary.BuildFolder}");
                    }
                    yield return new ExitPlayMode();
                    Assert.AreEqual(PurrOptimizedPlay.Step.Off, PurrOptimizedPlay.Now, $"{name} ended");
                    matches.Add(PlayAgainTests.Ticks(path));
                    Assert.IsTrue(matches.Last().ContainsKey(MatchRecord.LastTick), $"{name} wrote the match to its last tick");
                }
                Assert.AreEqual(0u, PlayAgainTests.Differs(matches[0], matches[1], out var how), $"one match, optimized or not, and it differs at {how}");
            }
            finally
            {
                EditorSettings.enterPlayModeOptionsEnabled = hadOptions;
                EditorSettings.enterPlayModeOptions = hadWhich;
            }
        }
    }
}
