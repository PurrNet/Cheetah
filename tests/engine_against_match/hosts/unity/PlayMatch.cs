// The match's run, in one editor. Each case file is a game: purr has a limit to how many kinds of object one game makes, which
// no real game comes near and all scenarios together are past. A game's scripts are compiled, its scenarios' scenes made of
// them with the bodies made the package's by its own menu's functions, the game built, and each scene played as a match of
// its own, paused and stepped a tick at a time, so that a frame shows a tick as it is, and nothing between two. What the
// compiler or the build refuses is said with its codes and left out, and the rest is built again.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.Compilation;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using Object = UnityEngine.Object;

namespace EngineAgainstMatch
{
    [InitializeOnLoad]
    static class PlayMatch
    {
        const int LongFrames = 3000;            // A match that hasn't come to its next tick by then won't,
        const double LongSeconds = 30;          // ...where that took a while too: a busy PC loads a scene in many quick frames

        static string Refusals => Run.Folder + "/refusals.txt"; // <script>\t<error or warning>\t<code>\t<message>, each the compiler gave
        static readonly List<CompilerMessage> compiled = new List<CompilerMessage>();
        static Kept kept;
        static readonly List<string> traces = new List<string>();
        static Trace trace;
        static PurrRunner runner;
        static int at = -1, waited;
        static double since;
        static uint last;
        static string state = "";

        static PlayMatch()
        {
            EditorApplication.update += Run.OrFail(Update);
            CompilationPipeline.assemblyCompilationFinished += (_, messages) => compiled.AddRange(messages);
            CompilationPipeline.compilationFinished += _ => Compiled();
        }

        static void Update()
        {
            if (!Run.AtRest || PurrBuild.Building) return;
            switch (Run.Step)
            {
                case "":
                case "next":
                    // The scripts come once this has loaded: a project whose scripts don't compile as the editor opens
                    // runs nothing of it
                    if (EditorApplication.isPlayingOrWillChangePlaymode) return;
                    PurrSettings.instance.buildWhileEditing = false;
                    EditorBuildSettings.scenes = new EditorBuildSettingsScene[0];
                    EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                    foreach (var folder in new[] { "Assets/Game", "Assets/Scenes", "Assets/Made" }) AssetDatabase.DeleteAsset(folder);
                    // (what purr wrote of the last game goes too: a build that fails leaves half of it, and then nothing compiles)
                    const string Written = "Packages/dev.purrnet.cheetah.generated";
                    if (Directory.Exists(Written)) foreach (var file in Directory.GetFiles(Written, "*.cs", SearchOption.AllDirectories)) File.Delete(file);
                    Directory.CreateDirectory("Assets/Game");
                    foreach (var file in Directory.GetFiles(Run.Folder, "*.cs")) File.Copy(file, "Assets/Game/" + Path.GetFileName(file), true);
                    Run.Step = "compiling";
                    AssetDatabase.Refresh();
                    if (!EditorApplication.isCompiling) Run.Step = "compiled"; // No script of theirs, or the last run's
                    return;
                case "compiled":
                    Run.Step = "making";
                    Cases.MakeAll(Simulate);
                    Refused();
                    Run.Step = "building";
                    return;
                case "building":
                    Build();
                    return;
                case "built":
                    Run.Step = "playing";
                    EditorApplication.EnterPlaymode();
                    return;
                case "playing":
                    if (Application.isPlaying) Play();
                    return;
            }
        }

        // ---- The compile ----

        static void Compiled()
        {
            var messages = compiled.ToArray();
            compiled.Clear();
            if (Run.Step != "compiling") return;
            var gone = new HashSet<string>();
            using (var said = File.AppendText(Refusals))
            {
                foreach (var m in messages)
                {
                    var script = ScriptOf(m.file);
                    var error = m.type == CompilerMessageType.Error;
                    if (script == null)
                    {
                        if (error) { Run.Fail("the compiler refuses what is no scenario's script: " + m.message); return; }
                        continue;
                    }
                    var (code, text) = Coded(m.message);
                    said.WriteLine(Refusal(script, error, code, text));
                    if (error) gone.Add(script);
                }
            }
            if (gone.Count == 0)
            {
                Run.Step = "compiled";
                return;
            }
            Run.Say($"the compiler refuses {gone.Count} scripts: {string.Join(", ", gone)}");
            Without(gone);
        }

        // A compiler's message as its code and its text. Unity 7 says the text alone, and has the code in its log
        static (string, string) Coded(string message)
        {
            const string both = @"\b(error|warning) ([A-Z]+\d+): (.*)$";
            var its = Regex.Match(message, both, RegexOptions.Singleline);
            if (its.Success) return (its.Groups[2].Value, its.Groups[3].Value);
            using var log = new StreamReader(new FileStream(Application.consoleLogPath, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete));
            var first = ": " + message.Split('\n')[0].TrimEnd();
            while (log.ReadLine() is { } line)
                if (line.TrimEnd().EndsWith(first, StringComparison.Ordinal) && Regex.Match(line, both) is { Success: true } logged) return (logged.Groups[2].Value, message);
            return ("", message);
        }

        // Compiles again with these scripts gone
        static void Without(HashSet<string> gone)
        {
            foreach (var script in gone)
            {
                foreach (var file in new[] { script + ".cs", script + "Read.cs" }) AssetDatabase.DeleteAsset("Assets/Game/" + file);
            }
            EditorApplication.delayCall += () => { AssetDatabase.Refresh(); CompilationPipeline.RequestScriptCompilation(); };
        }

        static string Refusal(string script, bool error, string code, string message) => $"{script}\t{(error ? "error" : "warning")}\t{code}\t{message.Replace('\n', ' ').Replace("\r", "")}";

        static string ScriptOf(string file)
        {
            file = "/" + (file ?? "").Replace('\\', '/'); // (Unity 7 says Game/Holder.cs of what Unity 6 says Assets/Game/Holder.cs of)
            var name = Path.GetFileNameWithoutExtension(file);
            return !file.Contains("/Game/") ? null : name.EndsWith("Read", StringComparison.Ordinal) ? name.Substring(0, name.Length - 4) : name;
        }

        // Each scenario that has a script the compiler refused, which its scene was made without
        static void Refused()
        {
            var all = Kept.Read();
            var lines = File.Exists(Refusals) ? File.ReadAllLines(Refusals).Select(l => l.Split('\t')).ToList() : new List<string[]>();
            foreach (var one in all.scenarios.ToArray())
            {
                var its = lines.Where(l => one.scripts.Contains(l[0])).ToList();
                foreach (var l in its) Said(all, one, l[1] == "error" ? l[2].Length == 7 && l[2].StartsWith("PCS") ? "refused" : "broken" : "warned", l[2], l[3]);
                if (its.Any(l => l[1] == "error")) Drop(all, one);
            }
            all.Write();
        }

        static void Said(Kept all, Scenario one, string state, string code, string message)
        {
            if (!all.said.Any(s => s.scenario == one.name && s.code == code && s.state == state))
                all.said.Add(new Said { scenario = one.name, state = state, code = code, message = message });
        }

        static void Drop(Kept all, Scenario one)
        {
            AssetDatabase.DeleteAsset(one.scene);
            foreach (var asset in one.assets) AssetDatabase.DeleteAsset(asset);
            all.dropped.Add(one);
            all.scenarios.Remove(one);
        }

        // ---- The scenes ----

        // An object made with Unity's own bodies, joints and animator, made the match's as its right-clicks do
        static void Simulate(GameObject root)
        {
            PurrBodies.MakeSimulated(root);
            var menu = typeof(PurrBodies).Assembly.GetType("PurrNet.Cheetah.Editor.PurrAnimatorMenu").GetMethod("MakeSimulated", System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic);
            foreach (var animator in root.GetComponentsInChildren<Animator>(true).Where(a => !Cases.IsUnitys(a.gameObject))) menu.Invoke(null, new object[] { animator, false });
        }

        // ---- The build ----

        static void Build()
        {
            var all = Kept.Read();
            if (all.scenarios.Count == 0)
            {
                Run.Done(traces);
                return;
            }
            EditorBuildSettings.scenes = all.scenarios.Select(s => new EditorBuildSettingsScene(s.scene, true)).ToArray();
            AssetDatabase.SaveAssets(); // (purr reads that list's file, and the runner what the editor has: the first scene of another list stands still)
            PurrBuild.Changed();
            var built = PurrBuild.Now();
            Run.Say($"{all.scenarios.Count} scenarios {(built ? "built" : "refused")}");
            // A scene it names goes, and else a script it refuses goes from the project, and the scenes are made again without it
            var wrong = PurrBuild.Messages.Where(m => m.error && ScriptOf(m.file) != null && !all.scenarios.Any(s => m.text.Contains(s.scene))).ToList();
            if (wrong.Count > 0)
            {
                File.AppendAllLines(Refusals, wrong.Select(m => Refusal(ScriptOf(m.file), true, Regex.Match(m.text, @"\b(P[A-Z]{2}\d{4})\b").Value, m.text)));
                Run.Step = "compiling";
                Without(new HashSet<string>(wrong.Select(m => ScriptOf(m.file))));
                return;
            }
            var of = all.scenarios.ToDictionary(s => s, s => new HashSet<string>(s.assets.Append(s.scene).Concat(s.scripts.Select(n => $"Assets/Game/{n}.cs"))));
            var asked = all.scenarios.ToArray(); // (a second message of one that's dropped is still its own)
            var dropped = 0;
            foreach (var m in PurrBuild.Messages)
            {
                var code = Regex.Match(m.text, @"\b(P[A-Z]{2}\d{4})\b");
                var named = asked.Where(s => m.text.Contains(s.scene)).ToArray();
                foreach (var one in named.Length > 0 ? named : asked.Where(s => m.file != null && of[s].Contains(m.file)).ToArray())
                {
                    Said(all, one, !m.error ? "warned" : code.Success ? "refused" : "broken", code.Value, m.text);
                    if (!m.error || !all.scenarios.Contains(one)) continue;
                    Drop(all, one);
                    dropped++;
                }
            }
            if (!built && dropped == 0)
            {
                Run.Fail("the build failed, of no scenario:\n" + string.Join("\n", PurrBuild.Messages.Where(m => m.error).Select(m => $"{m.file}:{m.line}: {m.text}")));
                return;
            }
            all.Write();
            if (built) Run.Step = "built"; // (once the C# purr wrote of the game is compiled: Update waits for it)
        }

        // ---- The match ----

        static void Play()
        {
            if (kept == null)
            {
                kept = Kept.Read();
                var later = typeof(PurrRunner).GetField("LaterRunners", System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.NonPublic);
                later.SetValue(null, false); // Each match's runner is made here
                Cases.FrameATick();
                Loops.First<UnityEngine.PlayerLoop.PostLateUpdate>(new UnityEngine.LowLevel.PlayerLoopSystem.UpdateFunction(Run.OrFail(Frame)));
                Next();
            }
        }

        static void Next()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            runner = null;
            trace = null;
            waited = 0;
            since = EditorApplication.timeSinceStartup;
            if (++at == kept.scenarios.Count)
            {
                state = "";
                Run.Done(traces);
                return;
            }
            state = "loading";
            EditorSceneManager.LoadSceneAsyncInPlayMode(kept.scenarios[at].scene, new LoadSceneParameters(LoadSceneMode.Single));
        }

        // As a frame ends, its scripts' Update and the runner's done
        static void Frame()
        {
            if (state.Length == 0) return;
            if (++waited > LongFrames && EditorApplication.timeSinceStartup - since > LongSeconds)
            {
                Broken($"the match didn't come to {(trace == null ? "its first tick" : $"tick {trace.Ticks + 1}")}: {(runner == null ? "no runner" : $"{runner.message} {runner.state} {runner.travel.state} {runner.travel.why}")}");
                return;
            }
            switch (state)
            {
                case "loading":
                    if (SceneManager.GetActiveScene().path != kept.scenarios[at].scene || !SceneManager.GetActiveScene().isLoaded) return;
                    var made = new GameObject("Purr");
                    made.SetActive(false);
                    runner = made.AddComponent<PurrRunner>();
                    runner.tickRate = Mathf.RoundToInt(1 / Time.fixedDeltaTime);
                    made.SetActive(true);
                    if (!runner.running) { Broken("the runner doesn't run: " + runner.message); return; }
                    runner.KeepTicks();
                    if (!runner.Request(PurrRequest.Start)) { Broken("the match can't be started: " + runner.message); return; }
                    state = "starting";
                    return;
                case "starting":
                    // Paused in one of its first frames, a match steps to its first tick (purr/embed.h, purr_embed_step)
                    if (!runner.Pause()) return;
                    last = runner.travel.shown;
                    if (last != 0 || !runner.Step()) { Broken($"the match can't be paused before its first tick: {last} {runner.travel.why}"); return; }
                    trace = new Trace(kept.scenarios[at]);
                    state = "playing";
                    return;
                case "playing":
                    var travel = runner.travel;
                    if (travel.state != PurrTravelState.Paused || travel.shown == last)
                    {
                        if (travel.state == PurrTravelState.Paused && waited % 100 == 0) runner.Step();
                        return;
                    }
                    last = travel.shown;
                    waited = 0;
                    since = EditorApplication.timeSinceStartup;
                    // A scene with nothing simulated has no match of its own: the game's first scene is opened beside it, and
                    // what it stands on is that one's (docs/pages/scenes.md)
                    if (SceneManager.sceneCount > 1)
                    {
                        Broken("nothing in this scene is simulated, so the match opened the game's first scene beside it. Give it a simulated object");
                        return;
                    }
                    trace.Tick();
                    if (trace.Ticks == kept.scenarios[at].ticks)
                    {
                        traces.Add(trace.Json());
                        Next();
                    }
                    else if (!runner.Step()) Broken($"the match can't be stepped past tick {last}: {runner.travel.why}");
                    return;
            }
        }

        static void Broken(string why)
        {
            traces.Add(Trace.Broken(kept.scenarios[at], why));
            Next();
        }
    }
}
