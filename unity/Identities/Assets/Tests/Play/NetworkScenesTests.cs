// A network that loads Unity's scenes (IPurrNetworkScenes, as PurrNet's scene module does) and unloads one before the
// match has it: before the match hears the scene came, before its root of that scene is there, or as it starts with
// that scene. The network has the last word: the scene stays out, and nothing asks the network to load it again.
// Before, a menu the network replaced as the match started was loaded over the level that took its place.
// The network here is the tests' own, so that each case is held open for as many frames as it needs; PurrNet's is in
// unity/tests/transports (ManagerScenesHostTests). The scenes are opened by their paths, which only an editor does.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;
using Session = PurrNet.Cheetah.Session;

namespace Identities.Tests
{
    public class NetworkScenesTests
    {
        const string First = "Assets/Scenes/Arena.unity"; // Build Settings' first
        const string Bells = "Assets/Scenes/Bells.unity";
        const string Stops = "Assets/Scenes/Stops.unity";

        // Carries nothing, and has the scenes it loaded
        sealed class SceneNetwork : MonoBehaviour, IPurrNetwork, IPurrNetworkScenes
        {
            public readonly List<string> asked = new List<string>(); // What the match had it load
            readonly HashSet<Scene> had = new HashSet<Scene>();

            public int Datagram => 0;
            public void BeforeFrame(PurrRunner runner) { }
            public void AfterFrame(PurrRunner runner) { }
            public void Stop(PurrRunner runner) { }

            // As the game's own code has PurrNet do it
            public IEnumerator Loads(PurrRunner runner, string path)
            {
                yield return EditorSceneManager.LoadSceneAsyncInPlayMode(path, new LoadSceneParameters(LoadSceneMode.Additive));
                var scene = SceneManager.GetSceneAt(SceneManager.sceneCount - 1);
                Assert.AreEqual(path, scene.path);
                Has(runner, scene);
            }

            public void Has(PurrRunner runner, Scene scene)
            {
                had.Add(scene);
                runner.SceneCame(scene);
            }

            public bool Load(PurrRunner runner, string path, out bool began)
            {
                asked.Add(path);
                began = EditorSceneManager.LoadSceneAsyncInPlayMode(path, new LoadSceneParameters(LoadSceneMode.Additive)) != null;
                return true;
            }

            public bool Unload(PurrRunner runner, Scene scene, out bool began)
            {
                began = false; // It keeps them till the test unloads them
                return true;
            }

            public bool Unloaded(PurrRunner runner, Scene scene) => had.Remove(scene);
        }

        PurrRunner runner;
        SceneNetwork network;
        GameObject launcher;

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            PurrRunner.LaterRunners = false;
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        static bool Shown(Component item) => item != null && item.TryGetComponent<PurrEntity>(out var view) && view.showing;
        static bool BellShown() => Shown(Object.FindAnyObjectByType<Bell>());

        static Scene Loaded(string path) => SceneManager.GetSceneByPath(path);

        // The Arena played, its match on the tests' network
        IEnumerator Play()
        {
            yield return SceneManager.LoadSceneAsync(First, LoadSceneMode.Single);
            launcher = GameObject.Find("Launcher");
            var made = new GameObject("Purr");
            made.SetActive(false);
            network = made.AddComponent<SceneNetwork>();
            runner = made.AddComponent<PurrRunner>();
            made.SetActive(true);
            runner.Request(PurrRequest.Start);
            Assert.AreSame(network, runner.network, "the network beside the runner is its own");
            network.Has(runner, launcher.scene);
            yield return Until(() => Shown(launcher.transform), 30, "the match to show the Arena");
        }

        // Ticks enough for whatever was said of the scenes to be in the match, and for a scene it asked for to load
        IEnumerator StaysOut(string path)
        {
            var until = Time.realtimeSinceStartup + 2;
            while (Time.realtimeSinceStartup < until)
            {
                CollectionAssert.DoesNotContain(network.asked, path, "the network unloaded it, and is asked for it again");
                Assert.IsFalse(Loaded(path).IsValid(), "the scene the network unloaded is there again");
                yield return null;
            }
        }

        [UnityTest]
        public IEnumerator ASceneThatWentBeforeTheMatchHeardItCameStaysOut()
        {
            yield return Play();
            Session.Leave();
            yield return Until(() => runner.state == PurrSessionState.Offline, 10, "the match to end");
            yield return network.Loads(runner, Stops);
            yield return network.Loads(runner, Bells);
            yield return SceneManager.UnloadSceneAsync(Loaded(Stops));
            Session.Start();
            yield return Until(BellShown, 30, "the next match to show the scene the network still has");
            yield return StaysOut(Stops);
            Assert.IsEmpty(network.asked, "every scene of the match was there");
        }

        [UnityTest]
        public IEnumerator ASceneThatWentBeforeTheMatchsRootOfItCameStaysOut()
        {
            yield return Play();
            runner.LoadsScenes = false; // Held where the match has the scene and nothing shows it yet
            yield return network.Loads(runner, Bells);
            var ticks = runner.status.verifiedTick;
            yield return Until(() => runner.status.verifiedTick > ticks + 5, 10, "the match to have the scene");
            yield return SceneManager.UnloadSceneAsync(Loaded(Bells));
            runner.LoadsScenes = true;
            yield return StaysOut(Bells);
            Assert.IsTrue(Shown(launcher.transform), "the Arena is the match's still");

            // ...till the network loads it again
            yield return network.Loads(runner, Bells);
            yield return Until(BellShown, 30, "the match to show the scene the network loaded again");
            Assert.IsEmpty(network.asked);
        }

        // The runner begins in a menu, Build Settings' first scene, as the network is loading the level in its place
        [UnityTest]
        public IEnumerator TheSceneAMatchStartsWithStaysOutWhereTheNetworkReplacedIt()
        {
            yield return SceneManager.LoadSceneAsync(First, LoadSceneMode.Single);
            var made = new GameObject("Purr");
            made.SetActive(false);
            Object.DontDestroyOnLoad(made);
            network = made.AddComponent<SceneNetwork>();
            runner = made.AddComponent<PurrRunner>();
            made.SetActive(true);
            runner.Request(PurrRequest.Start);
            runner.LoadsScenes = false;
            network.Has(runner, Loaded(First));
            yield return network.Loads(runner, Bells);
            yield return SceneManager.UnloadSceneAsync(Loaded(First));
            runner.LoadsScenes = true;
            yield return Until(BellShown, 30, "the match to show the level");
            yield return StaysOut(First);
            Assert.IsEmpty(network.asked, "every scene of the match was there");
        }
    }
}
#endif
