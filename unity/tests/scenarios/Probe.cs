// Play Mode Scenarios started on a game whose build is owed (unity/tests/scenarios.mjs).
// One editor plays every case, through the loads of its scripts, with Unity's own scenario runner and its main editor
// as the scenario's one instance: another would open an editor's window.
using System;
using System.IO;
using System.Linq;
using System.Reflection;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

[InitializeOnLoad]
static class ScenarioProbe
{
    const BindingFlags Any = BindingFlags.Static | BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.FlattenHierarchy;
    const string Mover = "Assets/Mover.cs", Broken = "Assets/Broken.purr", Scene = "Assets/Main.unity", Config = "Assets/Scenario.asset";
    static readonly string[] cases = { "owed", "late", "errors", "plain" };

    static int Case { get => SessionState.GetInt("probe.case", -1); set => SessionState.SetInt("probe.case", value); }
    static int Step
    {
        get => SessionState.GetInt("probe.step", 0);
        set { SessionState.SetInt("probe.step", value); SessionState.SetString("probe.at", DateTime.UtcNow.Ticks.ToString()); }
    }
    static double In => (DateTime.UtcNow.Ticks - long.Parse(SessionState.GetString("probe.at", "0"))) / 1e7;
    static int Cancelled { get => SessionState.GetInt("probe.cancelled", 0); set => SessionState.SetInt("probe.cancelled", value); }

    static ScenarioProbe()
    {
        if (!Application.isBatchMode || AssetDatabase.IsAssetImportWorkerProcess() || !Environment.GetCommandLineArgs().Contains("-scenario-probe")) return;
        EditorApplication.update += () =>
        {
            try { Update(); }
            catch (Exception e) { End(e.ToString()); }
        };
        EditorApplication.playModeStateChanged += change =>
        {
            if (change == PlayModeStateChange.ExitingEditMode) Cancelled++; // ...but for the last, which plays
        };
    }

    static void Say(string text) => Debug.LogFormat(LogType.Log, LogOption.NoStacktrace, null, "{0}", "[scenario] " + text);

    static void End(string failure)
    {
        if (failure != null) Say($"FAILED {(Case < 0 ? "setup" : cases[Case])} at step {Step}: {failure}");
        EditorApplication.Exit(failure == null ? 0 : 3);
    }

    static Type Find(params string[] names) => AppDomain.CurrentDomain.GetAssemblies().SelectMany(a => names.Select(a.GetType)).FirstOrDefault(t => t != null);

    static object Manager => Find("Unity.PlayMode.Editor.ScenarioManagerProvider", "Unity.PlayMode.Editor.PlayModeManager", "Unity.Multiplayer.PlayMode.Configurations.Editor.PlayModeManager").GetProperty("instance", Any).GetValue(null);

    static void Press(string button) => Manager.GetType().GetMethod(button, Any, null, Type.EmptyTypes, null).Invoke(Manager, null);

    static bool Rest => !EditorApplication.isCompiling && !EditorApplication.isUpdating && !PurrBuild.Building && !PurrBuild.GeneratedWaits;

    // A public field more: purr writes other C# of the class, which Unity has to compile
    static void Edit()
    {
        var text = File.ReadAllText(Mover);
        File.WriteAllText(Mover, text.Replace("public float speed = 5;", $"public float speed = 5;\n    public int added{DateTime.UtcNow.Ticks};"));
        AssetDatabase.Refresh();
    }

    // Play runs the class as it is saved, and no C# purr wrote of it waits for Unity's compile
    static bool Fits => !PurrBuild.GeneratedWaits && !EditorApplication.isCompiling
        && Type.GetType("Mover, Assembly-CSharp").GetFields().Count(f => f.Name.StartsWith("added")) == File.ReadAllText(Mover).Split("int added").Length - 1;

    static void Update()
    {
        if (Case >= 0 && In > 90) { End("nothing came of it in 90 seconds: playing " + EditorApplication.isPlaying + ", a scenario runs " + PurrScenarios.Running); return; }
        if (Case < 0)
        {
            if (!Rest) return;
            PurrBuild.AsEditor = true; // Play is refused and started again as in an editor somebody sits at
            var scene = EditorSceneManager.NewScene(NewSceneSetup.DefaultGameObjects);
            var runner = new GameObject("Runner").AddComponent<PurrRunner>();
            runner.startServerFlags = PurrRunner.DefaultServerFlags; // As one added in the editor
            runner.startClientFlags = PurrRunner.DefaultClientFlags;
            new GameObject("Mover").AddComponent(Type.GetType("Mover, Assembly-CSharp"));
            EditorSceneManager.SaveScene(scene, Scene);
            var config = ScriptableObject.CreateInstance(Find("Unity.Multiplayer.PlayMode.Editor.OrchestratedScenario", "Unity.Multiplayer.PlayMode.Editor.ScenarioConfig", "Unity.Multiplayer.PlayMode.Scenarios.Editor.ScenarioConfig"));
            AssetDatabase.CreateAsset(config, Config);
            Manager.GetType().GetProperty("ActivePlayModeConfig", Any).SetValue(Manager, config);
            if (!PurrBuild.Now()) { End("the game doesn't build"); return; }
            // As a build that hasn't ended when Play is pressed: it is owed till then
            PurrSettings.instance.buildWhileEditing = false;
            Case = 0;
            Step = 0;
            return;
        }
        var name = cases[Case];
        switch (Step)
        {
            case 0:
                if (!Rest || In < 1) return;
                if (name == "errors") File.WriteAllText(Broken, "this is no Purr\n");
                if (name == "errors") AssetDatabase.Refresh();
                if (name == "owed") Edit();
                Step = 1;
                return;
            case 1:
                if (!Rest || In < 0.5) return;
                Cancelled = 0;
                Step = 2;
                Press("Start");
                return;
            case 2:
                // An edit saved while the scenario starts its instances, after the build made for it
                if (name == "late")
                {
                    // Unity 6000.5 begins Play before the editor's next update, where there is no other instance to
                    // wait for: nothing can be saved in between
                    if (Cancelled > 0 && Application.unityVersion.StartsWith("6000.5.")) { Step = 5; return; }
                    if (Cancelled > 0) { End("Play began before the edit"); return; }
                    if (!Rest) return;
                    Edit();
                }
                Step = 3;
                return;
            case 3:
                if (name == "errors")
                {
                    if (PurrScenarios.Running || !Rest) return;
                    if (EditorApplication.isPlayingOrWillChangePlaymode || !PurrBuild.HasErrors) { End("a game with errors plays, or has none"); return; }
                    File.Delete(Broken);
                    AssetDatabase.Refresh();
                    Next(name + ": the scenario ended, and nothing plays");
                    return;
                }
                if (!EditorApplication.isPlaying || In < 6) return;
                if (!PurrScenarios.Running) { End("the main editor plays with no scenario running"); return; }
                if (!Fits) { End("Play runs C# of the game from before the edit"); return; }
                if (name == "late" ? Cancelled < 2 : Cancelled != 1) { End($"Unity began Play {Cancelled} times"); return; }
                Step = 4;
                Press("Stop");
                return;
            case 5:
                if (!EditorApplication.isPlaying || In < 2) return;
                SessionState.SetBool("probe.skipped", true);
                Step = 4;
                Press("Stop");
                return;
            case 4:
                if (EditorApplication.isPlayingOrWillChangePlaymode || PurrScenarios.Running) return;
                if (In < 3) return; // ...and it stays so
                Next(SessionState.GetBool("probe.skipped", false)
                    ? name + ": NOT RUN, this Unity began Play before the edit"
                    : $"{name}: played, after {Cancelled} starts of Play, and stopped in both");
                SessionState.EraseBool("probe.skipped");
                return;
        }
    }

    static void Next(string text)
    {
        Say(text);
        if (Case == cases.Length - 1) { Say("all passed"); End(null); return; }
        Case++;
        Step = 0;
    }
}
