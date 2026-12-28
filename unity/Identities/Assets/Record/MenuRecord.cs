// A player that opens in a menu, a scene with nothing simulated, plays the level the menu loads with plain
// SceneManager as it asks for a match: the match starts with that level (PurrRunner.LaterScene), and so does the next
// one after it left and went back to the menu (PurrRunner.NextStartsWith). For unity/tests/players.mjs --only menu,
// whose player is built with a Menu scene first in the list (Identities.Editor.PlayerBuilds, -purr-menu).
//
//   Identities.exe -purr-menu <file>    writes "ok", or "failed: ..." there, then quits: 0 where it played
//   index.html?purr-menu                the same, posted to the server the page came from

using System;
using System.Collections;
using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using Session = PurrNet.Cheetah.Session;

namespace Identities
{
    public sealed class MenuRecord : MonoBehaviour
    {
        string path, failed;

#if UNITY_WEBGL && !UNITY_EDITOR
        [System.Runtime.InteropServices.DllImport("__Internal")] static extern void MatchRecordPost(string record, string result);
#endif

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
        static void FromCommandLine()
        {
            if (Application.isEditor) return;
#if UNITY_WEBGL
            if (Application.absoluteURL.IndexOf("purr-menu", StringComparison.Ordinal) < 0) return;
            var to = "";
#else
            var args = Environment.GetCommandLineArgs();
            var at = Array.IndexOf(args, "-purr-menu");
            if (at < 0 || at + 1 >= args.Length) return;
            var to = args[at + 1];
#endif
            var made = new GameObject("Menu record");
            DontDestroyOnLoad(made);
            made.AddComponent<MenuRecord>().path = to;
        }

        IEnumerator Start()
        {
            yield return Play();
            var said = failed == null ? "ok" : "failed: " + failed;
            Debug.Log("[MenuRecord] " + said);
#if UNITY_WEBGL && !UNITY_EDITOR
            MatchRecordPost(said, failed == null ? "0" : "3");
#else
            File.WriteAllText(path, said);
            Application.Quit(failed == null ? 0 : 1);
#endif
        }

        IEnumerator Play()
        {
            if (SceneManager.GetActiveScene().name != "Menu") failed = "the player didn't open in the menu";
            else if (FindAnyObjectByType<PurrRunner>() != null) failed = "the menu has a runner before any level";
            if (failed != null) yield break;
            for (var round = 1; round <= 2 && failed == null; round++)
            {
                Session.Start();
                SceneManager.LoadScene("Arena");
                yield return Until(() => Shown() && PurrRunner.current.status.predictedTick >= 30, $"match {round} to show the level and run");
                if (failed != null) yield break;
                if (SceneManager.sceneCount != 1) failed = $"match {round} has {SceneManager.sceneCount} scenes open, not the level alone";
                if (failed != null || round == 2) yield break;
                Session.Leave();
                SceneManager.LoadScene("Menu");
                yield return Until(() => SceneManager.GetActiveScene().name == "Menu" && SceneManager.sceneCount == 1
                                         && PurrRunner.current.state == PurrSessionState.Offline, "the menu, in no match");
                for (var i = 0; i < 10; i++) yield return null;
                if (failed == null && PurrRunner.current.state != PurrSessionState.Offline) failed = "a match started in the menu";
            }
        }

        static bool Shown()
        {
            var launcher = GameObject.Find("Launcher");
            return PurrRunner.current != null && PurrRunner.current.state == PurrSessionState.Connected && launcher != null
                   && launcher.TryGetComponent<PurrEntity>(out var view) && view.showing;
        }

        IEnumerator Until(Func<bool> done, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > 60)
                {
                    failed = $"waited 60 seconds for {what} (scene {SceneManager.GetActiveScene().name}, {(PurrRunner.current == null ? "no runner" : PurrRunner.current.state.ToString())})";
                    yield break;
                }
                yield return null;
            }
        }
    }
}
