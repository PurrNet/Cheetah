// The Naps scene, played in Unity (Assets/Game/Napper.cs; the scene is Unity's own bytes, made by
// Assets/Editor/NapsSetup.cs): objects the simulation turns off and on, as Unity's own `SetActive` has them.
// The Napper turns the Sleeper, which the scene saved off, on in
// its 90th tick, and itself off in its 150th. An object off in the match is off for Unity: its [Simulate] method isn't
// run, nor a plain script's Update (Pulse), and every field stays as it was. The Candle's script, saved disabled, is
// off in the match until the Napper turns it on in its 60th tick (`candle.enabled = true`).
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
    public class NapsTests
    {
        const string Scene = "Assets/Scenes/Naps.unity";

        PurrRunner runner;
        Napper napper, sleeper;
        Candle candle;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            foreach (var found in SceneObjects.All<Napper>(inactive: true))
            {
                if (found.name == "Napper") napper = found;
                if (found.name == "Sleeper") sleeper = found;
            }
            candle = Object.FindAnyObjectByType<Candle>();
            Assert.IsNotNull(napper, "the Naps scene has the Napper");
            Assert.IsNotNull(sleeper, "...and the Sleeper");
            Assert.IsNotNull(candle, "...and the Candle");
            Assert.IsFalse(candle.enabled, "the scene saved the Candle's script disabled");
            Assert.IsFalse(sleeper.gameObject.activeSelf, "the scene saved the Sleeper off");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            PurrIdentities.RunnerForOpenScenes();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(napper.gameObject) && napper.ticks > 0, 30, "the match to show the Napper and tick it");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static bool Shown(GameObject item)
        {
            return item.TryGetComponent<PurrEntity>(out var view) && view.showing;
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
        public IEnumerator AnObjectSavedOffIsInTheMatchOffUntilTurnedOn()
        {
            Assert.Less(napper.ticks, napper.wakeAt, "the test looks at the Sleeper before the Napper turns it on");
            // The bake kept it: its entity is the match's, and Unity's object stays off, its Update not run
            Assert.IsTrue(sleeper.TryGetComponent<PurrEntity>(out _), "the Sleeper saved off is an entity of the match");
            Assert.IsFalse(sleeper.gameObject.activeSelf, "the Sleeper is off while its entity is");
            Assert.AreEqual(7, sleeper.ticks, "the Sleeper's [Simulate] method isn't run while it is off, and its field is what the scene saved");
            Assert.AreEqual(0, sleeper.GetComponent<Pulse>().frames, "Unity runs no Update of an object that is off");
            // The Napper's `sleeper.SetActive(true)` in its 90th tick: on for Unity, and its methods run from where it was
            yield return Until(() => sleeper.gameObject.activeSelf, 30, "the Napper to turn the Sleeper on");
            Assert.GreaterOrEqual(napper.ticks, napper.wakeAt, "the Sleeper is turned on in the Napper's 90th tick");
            yield return Until(() => sleeper.ticks >= 10 && sleeper.GetComponent<Pulse>().frames > 0, 30, "the Sleeper to tick from its 7 and Unity to run its Update");
        }

        [UnityTest]
        public IEnumerator AnObjectTheSimulationTurnsOffIsOffForUnityAndStops()
        {
            // The Napper's own `gameObject.SetActive(false)` in its 150th tick
            yield return Until(() => !napper.gameObject.activeSelf, 30, "the Napper to turn itself off");
            Assert.AreEqual(napper.napAt, napper.ticks, "the Napper turned itself off at the end of its 150th tick");
            Assert.AreEqual(1, napper.disables, "its [On] OnDisabled ran once, as it was turned off");
            Assert.AreEqual(0, sleeper.disables, "...and the Sleeper's never: it was never turned off");
            var frames = napper.GetComponent<Pulse>().frames;
            Assert.Greater(frames, 0, "Unity ran the Napper's Update while it was on");
            // A second of the match, by the Sleeper's ticks: the Napper's [Simulate] method and its Update aren't run
            var until = sleeper.ticks + 30;
            yield return Until(() => sleeper.ticks >= until, 30, "a second of the Sleeper's ticks");
            Assert.AreEqual(napper.napAt, napper.ticks, "the Napper's [Simulate] method isn't run while it is off");
            Assert.AreEqual(frames, napper.GetComponent<Pulse>().frames, "Unity runs no Update of the Napper while it is off");
            Assert.IsFalse(napper.gameObject.activeSelf, "the Napper stays off");
        }

        [UnityTest]
        public IEnumerator AScriptSavedDisabledIsOffUntilTheSimulationTurnsItOn()
        {
            Assert.Less(napper.ticks, napper.lightAt, "the test looks at the Candle before the Napper turns it on");
            Assert.IsTrue(candle.TryGetComponent<PurrEntity>(out _), "the Candle's object is an entity of the match");
            Assert.AreEqual(0, candle.ticks, "a script saved disabled runs no [Simulate] method");
            Assert.AreEqual(0, candle.starts, "...and is sent no Start");
            // The Napper's `candle.enabled = true` in its 60th tick: Start, then its [Simulate] method every tick
            yield return Until(() => candle.ticks > 0, 30, "the Napper to turn the Candle on");
            Assert.GreaterOrEqual(napper.ticks, napper.lightAt, "the Candle is turned on in the Napper's 60th tick");
            Assert.AreEqual(1, candle.starts, "Start, once, as it is first enabled");
            var until = candle.ticks + 10;
            yield return Until(() => candle.ticks >= until, 30, "ten more of the Candle's ticks");
            Assert.AreEqual(1, candle.starts, "...and never again");
        }

        [UnityTest]
        public IEnumerator UnitysScriptIsOnAndOffAsTheSimulationHasIt()
        {
            Assert.Less(napper.ticks, napper.lightAt, "the test looks at the Candle before the Napper turns it on");
            yield return null;
            Assert.IsFalse(candle.enabled, "Unity's script is disabled while the match has it off");
            Assert.AreEqual(0, candle.viewed + candle.updated, "...and runs neither its [View] method nor its Update");
            yield return Until(() => candle.ticks > 0, 30, "the Napper to turn the Candle on");
            yield return null;
            Assert.IsTrue(candle.enabled, "Unity's script is enabled once the match has it on");
            yield return Until(() => candle.viewed > 0 && candle.updated > 0, 30, "its [View] method and its Update to run");
            yield return Until(() => !candle.enabled, 30, "the Napper to turn the Candle off, 60 ticks later");
            yield return null;
            int viewed = candle.viewed, updated = candle.updated, ticks = candle.ticks, until = napper.ticks + 10;
            yield return Until(() => napper.ticks >= until, 30, "ten more of the Napper's ticks");
            Assert.AreEqual((viewed, updated, ticks), (candle.viewed, candle.updated, candle.ticks), "nothing of it runs while it is off");
        }
    }
}
#endif
