// The Stops scene, played in Unity (Assets/Game/Lantern.cs and Snuffer.cs; the scene is Unity's own bytes, made by
// Assets/Editor/StopsSetup.cs): another object's stops of a simulated class's coroutines, as Unity's own run has them
// (UnityStopsTests.cs). The lantern starts `Flicker` by its name and `Glow` by its call in its first tick, and each
// counts once there and once a tick after. The snuffer's `lantern.StopCoroutine("Flicker")` in the fifth tick ends
// the `Flicker` and leaves the `Glow`; its `lantern.StopAllCoroutines()` in the tenth ends the `Glow`.
// The scene is not in Build Settings (the game starts in the Arena), so it is opened by its path, which an editor
// does and a player doesn't: these are an editor's tests.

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
    public class StopsTests
    {
        const string Scene = "Assets/Scenes/Stops.unity";

        PurrRunner runner;
        Lantern lantern;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            lantern = Object.FindAnyObjectByType<Lantern>();
            Assert.IsNotNull(lantern, "the Stops scene has a Lantern");
            Assert.IsNotNull(Object.FindAnyObjectByType<Snuffer>(), "...and a Snuffer");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            PurrIdentities.RunnerForOpenScenes();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        // Waits for `done`, by the clock
        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        [UnityTest]
        public IEnumerator AnotherObjectsStopsEndWhatTheyName()
        {
            yield return Until(() => lantern.ticks >= 6, 30, $"the lantern's sixth tick (it is at {lantern.ticks})");
            Assert.AreEqual(4, lantern.flickers, "`Flicker`, started by its name, counted in ticks 1 to 4: the stop by its name in tick 5 ended it");
            Assert.AreEqual(lantern.ticks, lantern.glows, "`Glow`, started by its call, goes on: the stop by `Flicker`'s name leaves it, as Unity's does");
            yield return Until(() => lantern.ticks >= 14, 30, $"the lantern's fourteenth tick (it is at {lantern.ticks})");
            Assert.AreEqual(4, lantern.flickers);
            Assert.AreEqual(9, lantern.glows, "`Glow` counted in ticks 1 to 9: the snuffer's StopAllCoroutines in tick 10 ended it");
        }
    }
}
#endif
