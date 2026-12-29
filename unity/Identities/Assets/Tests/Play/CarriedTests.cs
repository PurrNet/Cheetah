// A scene's object the match kept (DontDestroyOnLoad) or moved to another scene (SceneManager.MoveGameObjectToScene), on
// a machine that never had its scene, as one that joins after the scene went: the match's bytes are taken once the Dock
// scene is gone, everything here is let go, and a runner that has only the Bells scene open takes them in. The match has
// the Cargo and its Lid, so they are shown, made from the Dock's file, with nothing else of that scene.

#if UNITY_EDITOR
using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public class CarriedTests
    {
        const string Dock = "Assets/Scenes/Dock.unity", Bells = "Assets/Scenes/Bells.unity";
        const string Kept = "DontDestroyOnLoad"; // Unity's own scene for what is kept

        PurrRunner runner;

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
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

        static T[] All<T>() where T : Object
        {
#if UNITY_6000_5_OR_NEWER // (which has the search with no sort mode, and says the one with it is obsolete)
            return Object.FindObjectsByType<T>(FindObjectsInactive.Include);
#else
            return Object.FindObjectsByType<T>(FindObjectsInactive.Include, FindObjectsSortMode.None);
#endif
        }

        static bool Shows(Component one) => one != null && one.TryGetComponent<PurrEntity>(out var view) && view.showing;
        static bool Open(string scene) => SceneManager.GetSceneByName(scene).isLoaded;

        void Play()
        {
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner != null && runner.running, "the game started: Library/Purr has the build the run before this one made");
        }

        // The Dock beside the Bells, till `leave` has the Cargo out of the Dock and the Dock is gone. Then a runner of the
        // Bells alone takes the match in
        IEnumerator JoinAfter(Action<Cargo> leave, Func<Cargo, bool> left)
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Dock, new LoadSceneParameters(LoadSceneMode.Single));
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Bells, new LoadSceneParameters(LoadSceneMode.Additive));
            var cargo = Object.FindAnyObjectByType<Cargo>();
            Play();
            yield return Until(() => cargo.ticks > 0, 30, "the match to tick the Cargo");
            leave(cargo);
            yield return Until(() => left(cargo), 30, "the Cargo to leave the Dock");
            cargo.CloseScene();
            yield return Until(() => !Open("Dock"), 30, "the Dock scene to go");
            var ticks = cargo.ticks;
            yield return Until(() => cargo.ticks > ticks + 5, 30, "the Cargo to go on without its scene");
            var bytes = runner.SaveCheckpoint(out var why);
            Assert.IsNotNull(bytes, why);

            Object.Destroy(runner.gameObject);
            yield return null;
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Bells, new LoadSceneParameters(LoadSceneMode.Single));
            yield return null;
            Assert.IsEmpty(All<Cargo>(), "nothing here has a Cargo");
            Play();
            var bell = Object.FindAnyObjectByType<Bell>();
            yield return Until(() => Shows(bell), 30, "the Bells' own match");
            Assert.IsTrue(runner.LoadCheckpoint(bytes, out why), why);
            yield return Until(() => All<Cargo>().Length > 0 && Shows(One<Cargo>()) && Shows(One<CargoLid>()), 30, "the Cargo and its Lid to be shown");
        }

        // The one that shows an entity: a copy it was made from is there too, asleep under the runner
        static T One<T>() where T : Component
        {
            T one = null;
            foreach (var there in All<T>())
            {
                if (!Shows(there)) continue;
                Assert.IsNull(one, $"one {typeof(T).Name} is shown");
                one = there;
            }
            return one;
        }

        IEnumerator IsWhole(string scene)
        {
            Cargo cargo = One<Cargo>();
            CargoLid lid = One<CargoLid>();
            Assert.AreEqual(scene, cargo.gameObject.scene.name);
            Assert.AreEqual("Cargo", cargo.name);
            Assert.IsNull(cargo.transform.parent);
            Assert.AreEqual(new Vector3(3, 0, 0), cargo.transform.position, "where the match has it");
            Assert.AreSame(cargo.transform, lid.transform.parent);
            Assert.AreEqual(2, cargo.transform.childCount, "its plain objects come with it");
            Assert.IsTrue(cargo.gameObject.activeInHierarchy && lid.gameObject.activeInHierarchy);
            Assert.IsNotNull(cargo.prefab, "what it names among the project's assets is there");
            int ticks = cargo.ticks, lidTicks = lid.ticks;
            Assert.Greater(ticks, 5, "it has the match's values, not its scene's");
            yield return Until(() => cargo.ticks > ticks + 5 && lid.ticks > lidTicks + 5, 30, "the two to go on");
            Assert.IsFalse(Open("Dock"), "its scene isn't loaded for it");
        }

        [UnityTest]
        public IEnumerator WhatTheMatchKeptIsShownWhereItsSceneNeverWas()
        {
            // Its GameObject stays till its scene goes, so nothing in Unity says it was kept: a few ticks do
            var from = -1;
            yield return JoinAfter(cargo => { from = cargo.ticks; cargo.Keep(); }, cargo => cargo.ticks > from + 30);
            yield return IsWhole(Kept);
            var cargo = One<Cargo>();
            Object.Destroy(runner.gameObject);
            yield return null;
            yield return null;
            Assert.IsTrue(cargo == null, "it goes with its match");
        }

        [UnityTest]
        public IEnumerator WhatTheMatchMovedIsShownInTheSceneItIsIn()
        {
            yield return JoinAfter(cargo => cargo.Ship("Bells"), cargo => cargo.gameObject.scene.name == "Bells");
            yield return IsWhole("Bells");
            var cargo = One<Cargo>();
            cargo.CloseScene();
            yield return Until(() => cargo == null || !cargo.gameObject.activeInHierarchy, 30, "it to go with the scene it is in");
        }
    }
}
#endif
