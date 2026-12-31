// Unity's own run: makes the scenarios' scenes, and plays each as a plain Unity game does, in a project with no Cheetah in
// it. One scene after another, a fixed step in each frame, as fast as frames go. What a tick left is read as the next step
// begins, before any script of it runs, so with what Unity's messages, animation and coroutines did after the step.
using System.Collections.Generic;
using System.Linq;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace EngineAgainstMatch
{
    [InitializeOnLoad]
    static class PlayEngine
    {
        static List<Scenario> scenarios;
        static readonly List<string> traces = new List<string>();
        static Trace trace;
        static int at = -1;
        static bool loading;

        static PlayEngine()
        {
            EditorApplication.update += Run.OrFail(Update);
        }

        static void Update()
        {
            if (!Run.AtRest) return;
            switch (Run.Step)
            {
                case "":
                    Run.Step = "making";
                    Cases.MakeAll(null);
                    Run.Step = "playing";
                    if (Kept.Read().scenarios.Count == 0) Run.Done(traces);
                    else EditorApplication.EnterPlaymode();
                    return;
                case "playing":
                    if (!Application.isPlaying || scenarios != null) return;
                    scenarios = Kept.Read().scenarios;
                    Time.captureDeltaTime = Time.fixedDeltaTime;
                    Loops.First<UnityEngine.PlayerLoop.FixedUpdate>(new UnityEngine.LowLevel.PlayerLoopSystem.UpdateFunction(Run.OrFail(Step)));
                    Next();
                    return;
            }
        }

        // As a fixed step begins: what the one before left
        static void Step()
        {
            if (loading)
            {
                if (SceneManager.GetActiveScene().path != scenarios[at].scene) return;
                loading = false;
                trace = new Trace(scenarios[at]);
                return;
            }
            if (trace == null) return;
            trace.Tick();
            if (trace.Ticks < scenarios[at].ticks) return;
            traces.Add(trace.Json());
            trace = null;
            Next();
        }

        static void Next()
        {
            if (++at == scenarios.Count)
            {
                Run.Done(traces);
                return;
            }
            loading = true;
            Physics.gravity = new Vector3(0, -9.81f, 0); // What a script before set stays Unity's, and is no match's
            Physics2D.gravity = new Vector2(0, -9.81f);
            Physics.defaultMaxAngularSpeed = scenarios[at].topSpin; // Each case file's project has its own
            Physics2D.maxRotationSpeed = scenarios[at].topTurn;
            Time.timeScale = 1;
            EditorSceneManager.LoadSceneAsyncInPlayMode(scenarios[at].scene, new LoadSceneParameters(LoadSceneMode.Single));
        }
    }
}
