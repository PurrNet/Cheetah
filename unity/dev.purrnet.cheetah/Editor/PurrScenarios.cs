using System;
using System.Reflection;
using UnityEditor;

namespace PurrNet.Cheetah.Editor
{
    // Unity's Play Mode Scenarios (Multiplayer Play Mode), which start Play themselves once their other instances run,
    // and don't expect it refused. Up to Unity 6000.4 a Play that ends before it began is their main editor's step done:
    // the scenario lets go of the main editor, whose next Play it can't stop, and its other instances wait for that
    // Play's end for good. From 6000.5 on the scenario fails after five seconds, and a Play it didn't begin itself is
    // refused. So the game is built as a scenario starts, and Play is never refused under one without the scenario
    // stopped too.
    //
    // Unity has no public type for any of it. Where one of these isn't there (no scenarios in this editor, or a later
    // Unity's under other names), nothing is known of scenarios and Play is as without them.
    [InitializeOnLoad]
    static class PurrScenarios
    {
        const string PrepareKey = "PurrNet.Cheetah.ScenarioPrepare"; // One started, and the game isn't looked at for it yet
        const string AgainKey = "PurrNet.Cheetah.ScenarioAgain";     // One was stopped for Unity's compile, and is started after

        const BindingFlags Any = BindingFlags.Static | BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.FlattenHierarchy;

        static readonly PropertyInfo manager, runner, going, scenario, status;
        static readonly FieldInfo overall, state; // (overall: from Unity 6000.5 on, whose status has one of each stage too)
        static readonly MethodInfo start, stop, cancel;
        static bool stopping;       // Asked to stop, and Unity's Play button not told yet
        static double settledAt;    // When the instances of one that was stopped have been told to end

        static PurrScenarios()
        {
            if (PurrSettings.OnlyReads) return;
            // The editor's own modules from Unity 6000.5 on and from 6000.3 on, and Multiplayer Play Mode's assemblies (1.x) before
            var managers = Find("Unity.PlayMode.Editor.ScenarioManagerProvider", "Unity.PlayMode.Editor.PlayModeManager", "Unity.Multiplayer.PlayMode.Configurations.Editor.PlayModeManager");
            var runners = Find("Unity.Multiplayer.PlayMode.Editor.ScenarioRunner", "Unity.Multiplayer.PlayMode.Scenarios.Editor.ScenarioRunner");
            going = runners?.GetProperty("IsRunning", Any);
            scenario = runners?.GetProperty("ActiveScenario", Any);
            status = scenario?.PropertyType.GetProperty("StatusData", Any) ?? scenario?.PropertyType.GetProperty("Status", Any);
            overall = status?.PropertyType.GetField("OverallStatus", Any);
            state = (overall?.FieldType ?? status?.PropertyType)?.GetField("State", Any);
            start = managers?.GetMethod("Start", Any, null, Type.EmptyTypes, null);
            stop = managers?.GetMethod("Stop", Any, null, Type.EmptyTypes, null);
            cancel = runners?.GetMethod("StopScenario", Any, null, Type.EmptyTypes, null);
            manager = managers?.GetProperty("instance", Any);
            var started = scenario?.PropertyType.GetEvent("ScenarioStarted", Any);
            if (going == null || state == null || start == null || stop == null || cancel == null || manager == null || started == null) return;
            runner = runners.GetProperty("instance", Any);
            // (its handler takes the scenario, and an object is one too)
            var handler = new Action<object>(_ => Started());
            started.GetAddMethod(true).Invoke(null, new object[] { Delegate.CreateDelegate(started.EventHandlerType, handler.Target, handler.Method) });
        }

        static Type Find(params string[] names)
        {
            foreach (var assembly in PurrLoadedAssemblies.All)
                foreach (var name in names)
                    if (assembly.GetType(name) is Type found) return found;
            return null;
        }

        /// <summary>Whether a scenario runs: from its start until its last instance has stopped.</summary>
        internal static bool Running
        {
            get
            {
                if (runner == null) return false;
                // (the runner's own word from the press of Play to that of Stop, the scenario's until its steps have ended)
                var runs = runner.GetValue(null);
                if ((bool)going.GetValue(runs)) return true;
                var active = scenario.GetValue(runs);
                if (active as UnityEngine.Object == null) return false;
                var its = status.GetValue(active);
                return state.GetValue(overall == null ? its : overall.GetValue(its)).ToString() == "Running";
            }
        }

        static void Started()
        {
            SessionState.SetBool(PrepareKey, true);
            Prepare();
        }

        // The game is built as the scenario starts. Where purr wrote C# of it that Unity has to compile, or the game has
        // errors, the scenario is stopped here, before any of its instances is opened. (It can't be left to wait for
        // that compile: Unity goes on with a scenario after the scripts load only where one of its steps has ended.)
        // Scripts that still compile are waited for, as its steps wait for them (PurrBuild.Update asks again).
        internal static void Prepare()
        {
            if (!SessionState.GetBool(PrepareKey, false) || EditorApplication.isCompiling || EditorApplication.isUpdating) return;
            SessionState.EraseBool(PrepareKey);
            if (!Running || EditorApplication.isPlayingOrWillChangePlaymode) return;
            PurrBuild.ForScenario();
        }

        /// <summary>Stops the scenario that runs, if one does, as its own Stop button. `again`: started once Unity has
        /// compiled the game's C# (Again).</summary>
        internal static void Stop(bool again)
        {
            if (!Running) return;
            SessionState.SetBool(AgainKey, again);
            cancel.Invoke(null, null); // Its steps end from now on: one that hasn't begun never does
            stopping = true;
            settledAt = EditorApplication.timeSinceStartup + 1; // Its steps look every tenth of a second
            // The button's own state, which can't change from inside the start of a scenario
            EditorApplication.delayCall += () =>
            {
                stopping = false;
                stop.Invoke(manager.GetValue(null), null);
            };
        }

        /// <summary>Whether a scenario to start again is still stopping. The scripts' load would cut short the steps
        /// that close its instances.</summary>
        internal static bool Stopping => SessionState.GetBool(AgainKey, false) && (stopping || EditorApplication.timeSinceStartup < settledAt || Running);

        /// <summary>Starts the scenario Stop was to start again. False where there is none: Play is Unity's own.</summary>
        internal static bool Again()
        {
            if (!SessionState.GetBool(AgainKey, false)) return false;
            SessionState.EraseBool(AgainKey);
            if (runner == null) return false;
            start.Invoke(manager.GetValue(null), null);
            return true;
        }
    }
}
