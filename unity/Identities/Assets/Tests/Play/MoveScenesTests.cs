// SceneManager.MoveGameObjectToScene in simulated code (Assets/Game/Cargo.cs): the match's objects go to another of its
// scenes, and their GameObjects are in that Unity scene, so the unload of the scene they left leaves them and the unload
// of the one they are in takes them. The Dock scene played beside the Bells scene, both open in the editor.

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
    public class MoveScenesTests
    {
        const string Dock = "Assets/Scenes/Dock.unity", Bells = "Assets/Scenes/Bells.unity";

        PurrRunner runner;
        Cargo cargo, spare;
        CargoLid lid;

        [UnitySetUp]
        public IEnumerator PlayBoth()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Dock, new LoadSceneParameters(LoadSceneMode.Single));
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Bells, new LoadSceneParameters(LoadSceneMode.Additive));
            cargo = Object.FindAnyObjectByType<Cargo>();
            lid = Object.FindAnyObjectByType<CargoLid>();
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner != null && runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => cargo.ticks > 0 && lid.ticks > 0, 30, "the match to tick the Cargo");
            cargo.MakeSpare();
            yield return Until(() => (spare = Spare()) != null, 30, "the spare Cargo");
            Assert.AreEqual("Dock", cargo.gameObject.scene.name);
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        Cargo Spare()
        {
#if UNITY_6000_5_OR_NEWER // (which has the search with no sort mode, and says the one with it is obsolete)
            foreach (var one in Object.FindObjectsByType<Cargo>())
#else
            foreach (var one in Object.FindObjectsByType<Cargo>(FindObjectsSortMode.None))
#endif
            {
                if (one != cargo && one.ticks > 0) return one;
            }
            return null;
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

        static bool IsIn(Component one, string scene) => one != null && one.gameObject.scene.name == scene;
        static bool Open(string scene) => SceneManager.GetSceneByName(scene).isLoaded;

        [UnityTest]
        public IEnumerator WhatIsMovedStaysAsItsOldSceneGoesAndGoesWithItsNewOne()
        {
            cargo.Ship("Bells");
            yield return Until(() => IsIn(cargo, "Bells") && IsIn(spare, "Bells"), 30, "the Cargo and its spare in the Bells scene");
            Assert.IsNull(cargo.transform.parent, "a moved object is at the top of the scene");
            Assert.AreSame(cargo.transform, lid.transform.parent, "what is under it goes along");
            Assert.AreEqual(2, cargo.transform.childCount, "...and so do its plain objects");
            Assert.AreEqual(new Vector3(3, 0, 0), cargo.transform.position);
            Assert.AreEqual(new Vector3(7, 0, 0), spare.transform.position);

            cargo.CloseScene();
            yield return Until(() => !Open("Dock"), 30, "the Dock scene to go");
            int ticks = cargo.ticks, lidTicks = lid.ticks, spareTicks = spare.ticks;
            yield return Until(() => cargo.ticks > ticks + 5 && lid.ticks > lidTicks + 5 && spare.ticks > spareTicks + 5, 30, "the three to go on");
            Assert.IsTrue(cargo.gameObject.activeInHierarchy && spare.gameObject.activeInHierarchy);
#if UNITY_6000_5_OR_NEWER // (which has the search with no sort mode, and says the one with it is obsolete)
            Assert.AreEqual(2, Object.FindObjectsByType<Cargo>(FindObjectsInactive.Include).Length, "no other is made");
#else
            Assert.AreEqual(2, Object.FindObjectsByType<Cargo>(FindObjectsInactive.Include, FindObjectsSortMode.None).Length, "no other is made");
#endif

            cargo.CloseScene(); // The Bells, which the match is in now
            yield return Until(() => Gone(cargo) && Gone(spare) && Gone(lid), 30, "them to go with the Bells scene");
        }

        [UnityTest]
        public IEnumerator WhatIsMovedBackIsWhereItWas()
        {
            cargo.Ship("Bells");
            yield return Until(() => IsIn(cargo, "Bells") && IsIn(spare, "Bells"), 30, "the Cargo and its spare in the Bells scene");
            cargo.Ship("Dock");
            yield return Until(() => IsIn(cargo, "Dock") && IsIn(spare, "Dock"), 30, "both back in the Dock scene");
            Assert.AreEqual(new Vector3(3, 0, 0), cargo.transform.position);
            Assert.AreSame(cargo.transform, lid.transform.parent);
            cargo.CloseScene();
            yield return Until(() => Gone(cargo) && Gone(spare), 30, "them to go with the Dock scene");
            Assert.IsTrue(Open("Bells"));
        }

        [UnityTest]
        public IEnumerator ASceneTheMatchHasNotLoadedIsAnError()
        {
            LogAssert.Expect(LogType.Error, new System.Text.RegularExpressions.Regex("moves an object with `SceneManager.MoveGameObjectToScene`, but the match hasn't loaded the scene it goes to"));
            LogAssert.Expect(LogType.Error, new System.Text.RegularExpressions.Regex("moves an object with `SceneManager.MoveGameObjectToScene`, but the match hasn't loaded the scene it goes to"));
            cargo.Ship("Nowhere");
            var ticks = cargo.ticks;
            yield return Until(() => cargo.ticks > ticks + 30, 30, "thirty more ticks");
            Assert.IsTrue(IsIn(cargo, "Dock"));
        }

        static bool Gone(Component one) => one == null || !one.gameObject.activeInHierarchy;
    }
}
#endif
