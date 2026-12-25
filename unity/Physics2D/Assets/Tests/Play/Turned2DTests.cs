// The Turned2D scene, played in Unity (Assets/Editor/TurnedSetup2D.cs makes it): a
// one-way platform turned by its simulated class's code under a crate asleep on it lets the crate through, as Unity's
// own beside it does. Each side counted in its own steps: at the turn (the 100th) both crates rest on their platforms
// (the middle 3.75 up, within 2 cm), the first frame after both have begun to fall, and 40 steps after both are under the
// platform, within half a meter of each other (Box2D's and Unity's solvers part a little as they fall).
// The scene is not in Build Settings, so it is opened by its path: an editor's test.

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

namespace Yard2D.Tests
{
    public class Turned2DTests
    {
        const string Scene = "Assets/Scenes/Turned2D.unity";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("TurnCrate"), "the Turned2D scene has the crate (Assets/Editor/TurnedSetup2D.cs)");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
        }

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

        [UnityTest]
        public IEnumerator ACrateAsleepOnAPlatformTurnedFallsThroughAsUnitysOwn()
        {
            var mine = GameObject.Find("TurnPlatform").GetComponent<Turner2D>();
            var theirs = GameObject.Find("UnityTurnPlatform").GetComponent<UnityTurner2D>();
            var crate = GameObject.Find("TurnCrate").transform;
            var unityCrate = GameObject.Find("UnityTurnCrate").transform;
            float myAt = 0, theirAt = 0, myNext = 0, theirNext = 0, myAfter = 0, theirAfter = 0;
            // Each side's crate in the last frame before its turn, the first after, and the last by 40 steps after (a
            // frame may hold more than one of the simulation's ticks)
            bool Seen()
            {
                if (mine.ticks < 100) myAt = crate.position.y;
                else if (mine.ticks > 100 && myNext == 0) myNext = crate.position.y;
                if (mine.ticks <= 140) myAfter = crate.position.y;
                if (theirs.ticks < 100) theirAt = unityCrate.position.y;
                else if (theirs.ticks > 100 && theirNext == 0) theirNext = unityCrate.position.y;
                if (theirs.ticks <= 140) theirAfter = unityCrate.position.y;
                return mine.ticks >= 140 && theirs.ticks >= 140;
            }
            Time.captureDeltaTime = Time.fixedDeltaTime; // One step a frame, so each count is seen
            try
            {
                yield return Until(Seen, 60, "140 steps of each side");
            }
            finally
            {
                Time.captureDeltaTime = 0;
            }
            Debug.Log($"[measured] the simulation's crate at {myAt:0.000} before its platform turns, {myNext:0.000} the frame after, {myAfter:0.000} 40 steps after; " +
                      $"Unity's at {theirAt:0.000}, {theirNext:0.000}, {theirAfter:0.000}");
            Assert.AreEqual(3.75f, myAt, 0.02f, "the simulation's crate rested on its platform");
            Assert.AreEqual(3.75f, theirAt, 0.02f, "Unity's crate rested on its platform");
            Assert.Less(myNext, myAt, "the simulation's crate began to fall as soon as it turned");
            Assert.Less(theirNext, theirAt, "Unity's crate began to fall as soon as it turned");
            Assert.Less(myAfter, 2.75f, "the simulation's crate went through its platform");
            Assert.Less(theirAfter, 2.75f, "Unity's crate went through its platform");
            Assert.AreEqual(theirAfter, myAfter, 0.5f, "the two crates fell alike");
        }
    }
}
#endif
