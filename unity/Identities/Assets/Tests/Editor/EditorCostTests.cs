using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.TestTools;
using Debug = UnityEngine.Debug;

namespace Identities.EditorTests
{
    // What the package costs the editor it is in, outside Play: each frame at rest, a load of the scripts, and the
    // hints' work an object. Each test says what it measured as a `[measured]` line.
    //
    // The editor's callbacks are timed by Unity itself: it keeps a tracker for each method on EditorApplication.update,
    // delayCall, hierarchyChanged and playModeStateChanged (its internal EditorPerformanceTracker, the Performance
    // Tracker window's), named "<event>: <class>.<method>". A load of the scripts is timed by Unity, which
    // has a sample for each [InitializeOnLoad] class's constructor and [InitializeOnLoadMethod] where the diagnostic
    // switch EnableDomainReloadTimings is on, in its log. A Unity that has neither as read here skips the measure and says why.
    public class EditorCostTests
    {
        const BindingFlags Any = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Static | BindingFlags.Instance;
        const string Ours = "PurrNet.Cheetah";

        static readonly Type Trackers = typeof(EditorApplication).Assembly.GetType("UnityEditor.Profiling.EditorPerformanceTracker");

        static T Tracker<T>(string method, params object[] args) => (T)Trackers.GetMethod(method, Any, null, args.Select(a => a.GetType()).ToArray(), null).Invoke(null, args);

        static string[] TrackerNames() => Tracker<string[]>("GetAvailableTrackers");

        static string Microseconds(double ms) => (ms * 1000).ToString("0.0");

        // Busy for `us` microseconds: a callback of a known length, which says the trackers' unit
        static void Spin(double us)
        {
            var watch = Stopwatch.StartNew();
            while (watch.Elapsed.TotalMilliseconds * 1000 < us) { }
        }

        static void Calibrate() => Spin(200);

        [UnityTest]
        public IEnumerator WhatThePackageCostsAnEditorFrameAtRest()
        {
            if (Trackers == null) Assert.Ignore($"Unity {Application.unityVersion} has no EditorPerformanceTracker as it is read here");
            EditorApplication.update += Calibrate;
            try
            {
                // At rest: no build going on, nothing changed since the last
                Assert.IsTrue(PurrBuild.Now(), "the game builds");
                for (var i = 0; i < 30; i++) yield return null;
                foreach (var name in TrackerNames().Where(n => n.Contains(Ours) || n.Contains(nameof(EditorCostTests))))
                    Tracker<object>("Reset", name);
                var watch = Stopwatch.StartNew();
                const int Frames = 600;
                for (var i = 0; i < Frames; i++) yield return null;
                var seconds = watch.Elapsed.TotalSeconds;

                var calibration = TrackerNames().First(n => n.Contains(nameof(EditorCostTests)) && n.EndsWith(nameof(Calibrate)));
                var unit = Tracker<double>("GetAverageTime", calibration) / 0.2; // ms per ms: a 200-microsecond callback
                var lines = new StringBuilder();
                double sum = 0;
                foreach (var name in TrackerNames().Where(n => n.Contains(Ours)).OrderBy(n => n, StringComparer.Ordinal))
                {
                    var count = Tracker<int>("GetSampleCount", name);
                    if (count == 0) continue;
                    var total = Tracker<double>("GetTotalTime", name) / unit;
                    sum += total;
                    lines.Append($"\n  {name}: {count} calls, average {Microseconds(Tracker<double>("GetAverageTime", name) / unit)}, " +
                                 $"most {Microseconds(Tracker<double>("GetPeakTime", name) / unit)}, all {Microseconds(total)} microseconds");
                }
                Debug.Log($"[measured] the package's callbacks in {Frames} editor frames at rest ({seconds:0.00} s), Unity {Application.unityVersion}: " +
                          $"{Microseconds(sum / Frames)} microseconds a frame (the trackers' unit checked by a 200-microsecond callback: {unit:0.000} ms a ms){lines}");
            }
            finally
            {
                EditorApplication.update -= Calibrate;
            }
        }

        // Unity's log of a load of the scripts, with the diagnostic switch EnableDomainReloadTimings on, has each
        // callback and class constructor in it by name: the package's own lines are read from there
        const string LogAt = "EditorCostTests.LogAt";
        const string SwitchWas = "EditorCostTests.SwitchWas";
        const string Began = "EditorCostTests.Began";

        static object ReloadTimings() => typeof(Debug).GetMethod("GetDiagnosticSwitch", Any)?.Invoke(null, new object[] { "EnableDomainReloadTimings" });

        static PropertyInfo SwitchValue(object diagnostic) => diagnostic.GetType().GetProperty("value", Any);

        // Turns the timings on, and notes where the log is now; false where this Unity hasn't them as read here
        static bool TimeReloads()
        {
            var diagnostic = ReloadTimings();
            if (diagnostic == null) return false;
            SessionState.SetBool(SwitchWas, (bool)SwitchValue(diagnostic).GetValue(diagnostic));
            SwitchValue(diagnostic).SetValue(diagnostic, true);
            SessionState.SetString(LogAt, new FileInfo(Application.consoleLogPath).Length.ToString());
            SessionState.SetString(Began, DateTime.UtcNow.Ticks.ToString());
            return true;
        }

        static double SinceBegan() => (DateTime.UtcNow.Ticks - long.Parse(SessionState.GetString(Began, "0"))) / 10000.0;

        // What the log says of each load since TimeReloads: its whole time, and the package's lines (each callback,
        // constructor and method of PurrNet.Cheetah's, with its time), outermost only
        static string Reloads(out double ours)
        {
            var diagnostic = ReloadTimings();
            SwitchValue(diagnostic).SetValue(diagnostic, SessionState.GetBool(SwitchWas, false));
            var log = "";
            using (var stream = new FileStream(Application.consoleLogPath, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
            {
                stream.Seek(long.Parse(SessionState.GetString(LogAt, "0")), SeekOrigin.Begin);
                log = new StreamReader(stream).ReadToEnd();
            }
            var text = new StringBuilder();
            ours = 0;
            var lines = log.Replace("\r", "").Split('\n');
            for (var i = 0; i < lines.Length; i++)
            {
                if (!lines[i].StartsWith("Domain Reload Profiling", StringComparison.Ordinal)) continue;
                text.Append("\n  ").Append(lines[i]);
                var inside = int.MaxValue; // The depth of a line of ours being gone through: what is under it is in it
                for (i++; i < lines.Length && lines[i].StartsWith("\t", StringComparison.Ordinal) || i < lines.Length && lines[i].StartsWith(" Thread", StringComparison.Ordinal); i++)
                {
                    var depth = lines[i].Length - lines[i].TrimStart('\t').Length;
                    if (depth > inside) continue;
                    inside = int.MaxValue;
                    var line = lines[i].Trim();
                    if (depth <= 2 && !line.StartsWith("UnityEditor", StringComparison.Ordinal)) text.Append("\n    ").Append(line);
                    else if (line.Contains(Ours) && !line.Contains(nameof(EditorCostTests)) && !line.StartsWith("Mono.JIT", StringComparison.Ordinal) && !line.StartsWith("GC.Alloc", StringComparison.Ordinal))
                    {
                        inside = depth;
                        text.Append("\n      ").Append(line);
                        var ms = System.Text.RegularExpressions.Regex.Match(line, @"(\d+)ms");
                        if (ms.Success && !line.Contains(".dll!")) ours += double.Parse(ms.Groups[1].Value);
                    }
                }
                i--;
            }
            return text.ToString();
        }

        [UnityTest, Timeout(900000)]
        public IEnumerator WhatALoadOfTheScriptsCostsThePackage()
        {
            if (!TimeReloads()) Assert.Ignore($"Unity {Application.unityVersion} has no diagnostic switch EnableDomainReloadTimings as it is read here");
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
            for (var i = 0; i < 10; i++) yield return null;
            Assert.IsFalse(PurrBuild.Building, "nothing builds while the scripts load");
            TimeReloads();
            EditorUtility.RequestScriptReload();
            yield return new WaitForDomainReload();
            var took = SinceBegan();
            var said = Reloads(out var ours);
            Debug.Log($"[measured] a load of the scripts with nothing building, Unity {Application.unityVersion}: {took:0} ms from its request to the test going on, " +
                      $"the package's own {ours:0} ms (its outermost lines, each to the millisecond){said}");
        }

        const string Edited = "Assets/Game/Health.cs";
        const string EditedFrom = "if (value < 100) value += 1;";
        const string EditedTo = "if (value < 101) value += 1;";

        static string EditedFile => Path.Combine(Path.GetDirectoryName(Application.dataPath), Edited);

        // A developer's change to a simulated method, saved: Unity compiles it (the analyzer lowers it), loads the
        // scripts, and purr builds the game; and the same change taken back. Timed from the save to each.
        [UnityTest]
        public IEnumerator WhatAnEditOfASimulatedScriptCosts()
        {
            if (ReloadTimings() == null) Assert.Ignore($"Unity {Application.unityVersion} has no diagnostic switch EnableDomainReloadTimings as it is read here");
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
            var text = File.ReadAllText(EditedFile);
            StringAssert.Contains(EditedFrom, text);
            for (var round = 0; round < 2; round++)
            {
                SessionState.SetInt("EditorCostTests.Round", round);
                for (var i = 0; i < 10; i++) yield return null;
                TimeReloads();
                File.WriteAllText(EditedFile, round == 0 ? text.Replace(EditedFrom, EditedTo) : text);
                AssetDatabase.Refresh();
                yield return new WaitForDomainReload();
                var loaded = SinceBegan();
                round = SessionState.GetInt("EditorCostTests.Round", 0);
                text = File.ReadAllText(EditedFile);
                if (round == 0) text = text.Replace(EditedTo, EditedFrom);
                // ...and purr's build of it, where it wasn't over before the load
                var limit = DateTime.UtcNow.AddSeconds(120);
                while ((PurrBuild.Building || PurrBuild.Stale()) && DateTime.UtcNow < limit) yield return null;
                var built = SinceBegan();
                Assert.IsFalse(PurrBuild.HasErrors, "the game builds");
                var said = Reloads(out var ours);
                Debug.Log($"[measured] a simulated method changed and saved ({(round == 0 ? "changed" : "changed back")}), Unity {Application.unityVersion}: " +
                          $"the scripts loaded {loaded:0} ms after the save, the game built {built:0} ms after it; the package's own lines in the loads {ours:0} ms{said}");
            }
        }

        const string Crowd = "Assets/Prefabs/Member.prefab";

        // The hints the Hierarchy and the Inspector show (PurrObjectHintsGUI) are worked out an object at a time, the
        // first time a row is drawn and again after any change to a scene, which forgets them all: what a row costs
        [Test]
        public void WhatTheHintsCostAnObject()
        {
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
            Assert.IsTrue(PurrObjectHints.Load(60), "purr's answer of the kinds is here");
            var lines = new StringBuilder();
            foreach (var scene in new[] { "Assets/Scenes/Arena.unity", "Assets/Scenes/Views.unity" })
            {
                EditorSceneManager.OpenScene(scene, OpenSceneMode.Single);
                var objects = SceneObjects.All<Transform>(inactive: true).Select(t => t.gameObject).ToArray();
                lines.Append($"\n  {Path.GetFileNameWithoutExtension(scene)}, {objects.Length} objects: {Each(objects)}");
            }
            // A thousand of the crowd's members in a scene of their own, as a large scene would have them
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var member = AssetDatabase.LoadAssetAtPath<GameObject>(Crowd);
            Assert.IsNotNull(member, Crowd);
            var crowd = new List<GameObject>();
            for (var i = 0; i < 1000; i++) crowd.Add((GameObject)PrefabUtility.InstantiatePrefab(member));
            var all = crowd.SelectMany(g => g.GetComponentsInChildren<Transform>(true)).Select(t => t.gameObject).ToArray();
            lines.Append($"\n  1,000 members not saved, {all.Length} objects: {Each(all)}");

            var follow = Times(200, PurrObjectHints.Follow);
            var poll = Times(200, () => PurrObjectHints.Poll());
            Debug.Log($"[measured] the hints, Unity {Application.unityVersion}, microseconds an object (middle of 7 passes, least and most){lines}" +
                      $"\n  the record looked at again (Follow, once a second): {follow}; purr's answer looked for (Poll, each frame): {poll}");
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        }

        static string Each(GameObject[] objects)
        {
            PurrObjectHints.Of(objects[0]); // Warm
            var passes = new double[7];
            for (var pass = 0; pass < passes.Length; pass++)
            {
                var watch = Stopwatch.StartNew();
                foreach (var go in objects) PurrObjectHints.Of(go);
                passes[pass] = watch.Elapsed.TotalMilliseconds * 1000 / objects.Length;
            }
            Array.Sort(passes);
            return $"{passes[3]:0.0} ({passes[0]:0.0} to {passes[6]:0.0}), {passes[3] * objects.Length / 1000:0.00} ms all";
        }

        static string Times(int count, Action what)
        {
            what();
            var took = new double[count];
            for (var i = 0; i < count; i++)
            {
                var watch = Stopwatch.StartNew();
                what();
                took[i] = watch.Elapsed.TotalMilliseconds * 1000;
            }
            Array.Sort(took);
            return $"{took[count / 2]:0.0} microseconds ({took[0]:0.0} to {took[count - 1]:0.0})";
        }
    }
}
