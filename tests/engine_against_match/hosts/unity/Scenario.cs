// The scenarios as Unity's own JSON keeps them between the steps of a run, which load the editor's scripts again, and as
// hosts/unity.mjs reads them.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEngine;

namespace EngineAgainstMatch
{
    [Serializable]
    public class Scenario
    {
        public string name, says, unit, scene;
        public string game; // The case file's class, whose scenarios are a game of their own as a match
        public int ticks, from = 1;
        public float topSpin, topTurn; // The project's Default Max Angular Speed, in radians a second, and in 2D its Max Rotation Speed, in degrees a step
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

        public static Kept Read() => JsonUtility.FromJson<Kept>(File.ReadAllText(Run.Folder + "/scenarios.json"));
        public void Write() => File.WriteAllText(Run.Folder + "/scenarios.json", JsonUtility.ToJson(this));
    }

    // A run plays a project's games one after another, each a folder of Games/: only.txt has the names of its scenarios,
    // scenarios.json and traces.json what came of it. Its place is in Unity's SessionState, which stays as scripts load again
    static class Run
    {
        /// <summary>The game's class, or "all" of them in one.</summary>
        public static string Game => Games[Now];
        public static string Folder => "Games/" + Game;

        static string[] Games => Directory.GetDirectories("Games").Select(Path.GetFileName).OrderBy(n => n, StringComparer.Ordinal).ToArray();

        static int Now
        {
            get => SessionState.GetInt("EngineAgainstMatch.Game", 0);
            set => SessionState.SetInt("EngineAgainstMatch.Game", value);
        }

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

        /// <summary>Goes on to the next game, or ends the run after the last.</summary>
        public static void Done(IEnumerable<string> traces)
        {
            File.WriteAllText(Folder + "/traces.json", "{" + string.Join(",\n", traces) + "}");
            Say(Game + " is done");
            if (Now + 1 < Games.Length)
            {
                Now++;
                Step = "next";
                if (EditorApplication.isPlaying) EditorApplication.ExitPlaymode();
                return;
            }
            Step = "over";
            EditorApplication.Exit(0);
        }
    }
}
