// A player joins a match again after it went on to another scene (Assets/Game/Trunk.cs), in a player's own build: what
// the match kept out of the first scene is there, whether a prefab made it, it was placed in the scene or it is the
// scene's own, though this machine loads that scene no more. For unity/tests/players.mjs --only kept, whose player opens
// in an empty Menu scene and has the Attic, Loft and Office scenes (Identities.Editor.PlayerBuilds, -purr-menu
// -purr-kept). Then the same of the Office's managers, which come out from under their parents as they keep themselves
// (Steward.cs, Janitor.cs, Doorman.cs). And a scene's plain objects are gone before the next one's wake (Sign.cs).
// KeptTests.cs and OfficeTests.cs ask more of the same in the editor, where the copies are made another way.
//
//   Identities.exe -purr-kept <file>    writes "ok", or "failed: ..." there, then quits: 0 where all of it was there

using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using Session = PurrNet.Cheetah.Session;

namespace Identities
{
    public sealed class KeptRecord : MonoBehaviour
    {
        const int Own = 1, Placed = 2, Made = 7;

        string path, failed;

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
        static void FromCommandLine()
        {
            if (Application.isEditor) return;
            var args = Environment.GetCommandLineArgs();
            var at = Array.IndexOf(args, "-purr-kept");
            if (at < 0 || at + 1 >= args.Length) return;
            var made = new GameObject("Kept record");
            DontDestroyOnLoad(made);
            made.AddComponent<KeptRecord>().path = args[at + 1];
        }

        IEnumerator Start()
        {
            Application.logMessageReceived += (said, _, type) =>
            {
                if ((type == LogType.Error || type == LogType.Exception) && failed == null) failed = said;
            };
            yield return Play();
            if (failed == null) yield return PlayTheOffice();
            var said = failed == null ? "ok" : "failed: " + failed;
            Debug.Log("[KeptRecord] " + said);
            File.WriteAllText(path, said);
            Application.Quit(failed == null ? 0 : 1);
        }

        IEnumerator Play()
        {
            Session.Start();
            SceneManager.LoadScene("Attic");
            yield return Until(() => In("Attic") && Trunks().Count == 2, "the match in the Attic");
            if (failed != null) yield break;
            Keeper().Make(Made);
            yield return Until(() => Trunks().Count == 3, "the Trunk the match makes");
            if (failed != null) yield break;
            var before = Trunks();
            before.Find(one => one.number == Made).Take(FindAnyObjectByType<Lamplet>());
            foreach (var one in before) one.Keep();
            yield return new WaitForSeconds(0.5f);
            Sign.Heard.Clear();
            Keeper().Go("Loft");
            yield return Until(() => In("Loft"), "the match to go on to the Loft");
            yield return AllThere("the player who stayed");
            if (failed != null) yield break;
            // (Sign.cs: LevelAgainTests.cs asks more of it in the editor, where the runner is told of the level another way)
            var signs = string.Join(", ", Sign.Heard);
            if (signs != "destroyed, awake, start") failed = "the Attic's objects weren't gone before the Loft's woke: " + signs;
            if (failed != null) yield break;
            foreach (var one in before)
            {
                if (one == null) failed = "a Trunk that was kept has another GameObject after the scene changed";
            }
            var match = PurrRunner.current.SaveCheckpoint(out var why);
            if (match == null) failed = why;
            if (failed != null) yield break;

            Session.Leave();
            SceneManager.LoadScene("Menu");
            yield return Until(() => In("Menu") && PurrRunner.current.state == PurrSessionState.Offline, "the menu, in no match");
            yield return new WaitForSeconds(0.5f);
            if (failed == null && Trunks().Count != 0) failed = $"{Trunks().Count} Trunks are in the menu";
            if (failed != null) yield break;

            // Again, as one who joins: with nothing of the Attic
            Session.Start();
            SceneManager.LoadScene("Loft");
            yield return Until(() => In("Loft") && Keeper().ticks > 10, "a match of the Loft alone");
            if (failed != null) yield break;
            if (Trunks().Count != 0) failed = "the Loft has a Trunk of its own";
            else if (!PurrRunner.current.LoadCheckpoint(match, out why)) failed = why;
            if (failed != null) yield break;
            yield return Until(() => Trunks().Count > 0 && In("Loft"), "the match it came back to");
            yield return AllThere("the player who came back");
            if (failed != null) yield break;

            // Back in the first scene, which has its own two again, and what was kept stays as it is
            before = Trunks();
            Keeper().Go("Attic");
            yield return Until(() => In("Attic") && Trunks().Count == 5, "the Attic again, its two Trunks beside the three kept");
            foreach (var one in before)
            {
                if (one == null && failed == null) failed = "a Trunk made for the player who came back went with the next scene";
            }
        }

        // The managers of the Office: from their scene, to one after it, and for one who joins there
        IEnumerator PlayTheOffice()
        {
            Session.Leave();
            SceneManager.LoadScene("Menu");
            yield return Until(() => In("Menu") && PurrRunner.current.state == PurrSessionState.Offline, "the menu, before the Office");
            yield return new WaitForSeconds(0.5f);
            if (failed != null) yield break;
            Session.Start();
            SceneManager.LoadScene("Office");
            yield return Until(() => In("Office") && Keeper().ticks > 10, "the match in the Office");
            yield return ManagersThere("the player in the Office");
            if (failed != null) yield break;
            Keeper().Go("Loft");
            yield return Until(() => In("Loft"), "the match to go on from the Office");
            yield return ManagersThere("the player who left the Office");
            if (failed != null) yield break;
            var match = PurrRunner.current.SaveCheckpoint(out var why);
            if (match == null) failed = why;
            if (failed != null) yield break;

            Session.Leave();
            SceneManager.LoadScene("Menu");
            yield return Until(() => In("Menu") && PurrRunner.current.state == PurrSessionState.Offline, "the menu, after the Office");
            yield return new WaitForSeconds(0.5f);
            if (failed == null && Count<Janitor>() + Count<Steward>() + Count<Doorman>() != 0) failed = "managers of the Office are in the menu";
            if (failed != null) yield break;
            Session.Start();
            SceneManager.LoadScene("Loft");
            yield return Until(() => In("Loft") && Keeper().ticks > 10, "a match of the Loft alone, again");
            if (failed == null && !PurrRunner.current.LoadCheckpoint(match, out why)) failed = why;
            yield return Until(() => Count<Janitor>() > 0 && In("Loft"), "the match that has the Office's managers");
            yield return ManagersThere("the player who joined after the Office");
        }

        IEnumerator ManagersThere(string who)
        {
            yield return new WaitForSeconds(1);
            Manager<Steward>(who, new Vector3(1, 0, 10));
            Manager<Janitor>(who, new Vector3(2, 0, 10));
            Manager<Porter>(who, new Vector3(3, 0, 0));
            Manager<Doorman>(who, new Vector3(4, 1, 0));
            if (failed == null && (Janitor.Instance == null || !Shows(Janitor.Instance))) failed = $"for {who}, Janitor.Instance isn't the match's";
        }

        void Manager<T>(string who, Vector3 at) where T : Component
        {
            if (failed != null) return;
            var what = $"for {who}, the {typeof(T).Name}";
            if (Count<T>() != 1)
            {
                failed = $"{what} is there {Count<T>()} times";
                return;
            }
            var one = FindAnyObjectByType<T>();
            if (!Shows(one)) failed = what + " shows nothing of the match";
            else if (one.transform.parent != null) failed = $"{what} is under {one.transform.parent.name}";
            else if (Vector3.Distance(one.transform.position, at) > 1e-4f) failed = $"{what} is at {one.transform.position}";
        }

        // The ones awake, whether they show the match's or not
        static int Count<T>() where T : Component
        {
#if UNITY_6000_5_OR_NEWER
            return FindObjectsByType<T>().Length;
#else
            return FindObjectsByType<T>(FindObjectsSortMode.None).Length;
#endif
        }

        IEnumerator AllThere(string who)
        {
            yield return new WaitForSeconds(1);
            var trunks = Trunks();
            foreach (var number in new[] { Own, Placed, Made })
            {
                var one = trunks.Find(trunk => trunk.number == number);
                var what = $"for {who}, the Trunk {number}";
                if (failed != null) yield break;
                if (one == null) failed = what + " isn't there";
                else if (one.transform.position != new Vector3(number, 0, 0)) failed = $"{what} is at {one.transform.position}";
                else if (one.ticks <= 10) failed = what + " hasn't the match's values";
                else if (one.GetComponentInChildren<Drawer>() == null) failed = what + " has no Drawer under it";
                else if (one.drawerPrefab == null) failed = what + " names no prefab";
                else if ((one.GetComponentInChildren<Lamplet>() != null) != (number == Made)) failed = what + (number == Made ? " hasn't the Lamplet it took" : " has a Lamplet");
            }
            if (trunks.Count != 3 && failed == null) failed = $"for {who}, {trunks.Count} Trunks are there";
            if (SceneManager.sceneCount != 1 && failed == null) failed = $"for {who}, {SceneManager.sceneCount} scenes are open";
        }

        static bool In(string scene) => SceneManager.sceneCount == 1 && SceneManager.GetActiveScene().name == scene && (scene == "Menu" || Keeper() != null);

        static bool Shows(Component one) => one.TryGetComponent<PurrEntity>(out var view) && view.showing;

        static AtticKeeper Keeper()
        {
            var one = FindAnyObjectByType<AtticKeeper>();
            return one != null && Shows(one) ? one : null;
        }

        static List<Trunk> Trunks()
        {
            var all = new List<Trunk>();
#if UNITY_6000_5_OR_NEWER // (which has the search with no sort mode, and says the one with it is obsolete)
            foreach (var one in FindObjectsByType<Trunk>())
#else
            foreach (var one in FindObjectsByType<Trunk>(FindObjectsSortMode.None))
#endif
            {
                if (Shows(one)) all.Add(one);
            }
            return all;
        }

        IEnumerator Until(Func<bool> done, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (failed == null && !done())
            {
                if (Time.realtimeSinceStartup - started > 20)
                    failed = $"waited 20 seconds for {what} (scene {SceneManager.GetActiveScene().name}, {SceneManager.sceneCount} open, {Trunks().Count} Trunks)";
                yield return null;
            }
        }
    }
}
