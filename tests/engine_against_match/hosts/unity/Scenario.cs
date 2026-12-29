// The scenarios as Unity's own JSON keeps them between the steps of a run, which load the editor's scripts again, and as
// hosts/unity.mjs reads them.
using System;
using System.Collections.Generic;
using System.IO;
using UnityEditor;
using UnityEngine;

namespace EngineAgainstMatch
{
    [Serializable]
    public class Scenario
    {
        public string name, says, unit, scene;
        public int ticks, from = 1;
        public List<Watched> watch = new List<Watched>();
        public List<Allowed> allow = new List<Allowed>();
        public List<string> scripts = new List<string>(); // The files of the simulated scripts it has, and
        public List<string> assets = new List<string>();  // the prefabs and other assets, both by their paths
    }

    // One value of the trace: `what` of the object at `path`, or the field `what` of its script `script`. `made`: the object
    // isn't in the scene file, so it's looked for by its name until it's there
    [Serializable]
    public class Watched
    {
        public string value, kind, path, script, what;
        public bool made;
    }

    [Serializable]
    public class Allowed
    {
        public string kind;
        public float within;
        public int ticks;
    }

    // What the match's build said of a scenario: `refused` with codes, `broken` with none, or what it warned of
    [Serializable]
    public class Said
    {
        public string scenario, state, code, message;
    }

    [Serializable]
    public class Kept
    {
        public List<Scenario> scenarios = new List<Scenario>();
        public List<Scenario> dropped = new List<Scenario>(); // Refused, or left out: none of them is played
        public List<Said> said = new List<Said>();

        public static Kept Read(string file) => JsonUtility.FromJson<Kept>(File.ReadAllText(file));
        public void Write(string file) => File.WriteAllText(file, JsonUtility.ToJson(this));
    }

    // A step of a run is a line in Unity's SessionState, which stays as scripts load again
    static class Run
    {
        public const string File_ = "scenarios.json", Traces = "traces.json", Only = "only.txt";

        public static string Step
        {
            get => SessionState.GetString("EngineAgainstMatch.Step", "");
            set => SessionState.SetString("EngineAgainstMatch.Step", value);
        }

        public static bool AtRest => !EditorApplication.isCompiling && !EditorApplication.isUpdating;

        /// <summary>Does it, and ends the run with what it threw: an editor that only logs that would wait for ever.</summary>
        public static EditorApplication.CallbackFunction OrFail(Action act) => () =>
        {
            try { act(); }
            catch (Exception e) { Fail(e.ToString()); }
        };

        public static void Say(string what) => Debug.LogFormat(LogType.Log, LogOption.NoStacktrace, null, "[against] {0:F1} s: {1}", EditorApplication.timeSinceStartup, what);

        public static void Fail(string why)
        {
            Debug.LogFormat(LogType.Log, LogOption.NoStacktrace, null, "[against] FAIL {0}", why);
            Step = "over";
            EditorApplication.Exit(3);
        }

        public static void Done()
        {
            Say("done");
            Step = "over";
            EditorApplication.Exit(0);
        }
    }
}
