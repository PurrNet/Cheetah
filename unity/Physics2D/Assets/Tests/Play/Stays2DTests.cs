// The Stays2D scene, played in Unity (Assets/Editor/StaysSetup2D.cs makes it):
// a simulated class's OnCollisionStay2D and OnTriggerStay2D come as Unity's own beside them, each side
// counted in its own steps (the simulation's ticks, Unity 2D's steps). Held the same: a first Stay the step after its
// Enter, a trigger's as a collision's, one a step a pair of colliders without a gap (two a step of the pair's two
// boxes), and none once the bodies sleep, the ball in the zone too (Unity 2D's, unlike PhysX's). How many steps a
// resting body takes to sleep is the solver's (measured in Stays2DMeasured), so a count of Stays is held to a range,
// from 5 to 40, and to no Stay once it sleeps, on both sides.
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
    public class Stays2DTests
    {
        const string Scene = "Assets/Scenes/Stays2D.unity";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("StayCrate"), "the Stays2D scene has the crate (Assets/Editor/StaysSetup2D.cs)");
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

        static Stayer2D Simulated(string name) => GameObject.Find(name).GetComponent<Stayer2D>();
        static UnityStayer2D Unitys(string name) => GameObject.Find("Unity" + name).GetComponent<UnityStayer2D>();

        [UnityTest]
        public IEnumerator AStayComesAsUnitysOwnDoes()
        {
            // Both sides 100 steps on: the crate and the ball long asleep
            yield return Until(() => GameObject.Find("StayCrate") != null && Simulated("StayCrate") != null && Simulated("StayCrate").ticks >= 100
                                     && Unitys("StayCrate").ticks >= 100, 30, "a hundred steps of each side");
            var crate = Simulated("StayCrate");
            var unityCrate = Unitys("StayCrate");
            var pair = Simulated("StayPair");
            var unityPair = Unitys("StayPair");
            var zone = Simulated("StayZone");
            var unityZone = Unitys("StayZone");
            Debug.Log($"[measured] crate: the simulation's Enter at {crate.enterAt}, Stays {crate.firstStay} to {crate.lastStay}, {crate.stays}; " +
                      $"Unity's Enter at {unityCrate.enterAt}, Stays {unityCrate.firstStay} to {unityCrate.lastStay}, {unityCrate.stays}");
            Debug.Log($"[measured] pair: the simulation's {pair.stays} Stays over {pair.staySteps} steps; Unity's {unityPair.stays} over {unityPair.staySteps}");
            Debug.Log($"[measured] zone: the simulation's Enter at {zone.triggerEnterAt}, Stays {zone.triggerFirstStay} to {zone.triggerLastStay} of {zone.ticks}, {zone.triggerStays}; " +
                      $"Unity's Enter at {unityZone.triggerEnterAt}, Stays {unityZone.triggerFirstStay} to {unityZone.triggerLastStay} of {unityZone.ticks}, {unityZone.triggerStays}");
            foreach (var (side, enterAt, firstStay, lastStay, stays, ticks) in new[]
                     {
                         ("the simulation's", crate.enterAt, crate.firstStay, crate.lastStay, crate.stays, crate.ticks),
                         ("Unity's", unityCrate.enterAt, unityCrate.firstStay, unityCrate.lastStay, unityCrate.stays, unityCrate.ticks),
                     })
            {
                Assert.GreaterOrEqual(enterAt, 1, $"{side} crate landed");
                Assert.AreEqual(enterAt + 1, firstStay, $"{side} crate's first Stay came the step after its Enter");
                Assert.AreEqual(lastStay - firstStay + 1, stays, $"{side} crate's Stays came one a step, with no gap");
                Assert.That(stays, Is.InRange(5, 40), $"{side} crate's Stays stopped as it slept");
                Assert.Less(lastStay, ticks - 20, $"{side} crate heard no Stay once asleep");
            }
            Assert.AreEqual(2 * unityPair.staySteps, unityPair.stays, "Unity's pair heard two Stays a step, one of each box");
            Assert.AreEqual(2 * pair.staySteps, pair.stays, "the simulation's pair heard two Stays a step, one of each box");
            Assert.Greater(pair.staySteps, 0, "the simulation's pair heard its Stays");
            foreach (var (side, enterAt, firstStay, lastStay, stays, ticks) in new[]
                     {
                         ("the simulation's", zone.triggerEnterAt, zone.triggerFirstStay, zone.triggerLastStay, zone.triggerStays, zone.ticks),
                         ("Unity's", unityZone.triggerEnterAt, unityZone.triggerFirstStay, unityZone.triggerLastStay, unityZone.triggerStays, unityZone.ticks),
                     })
            {
                Assert.GreaterOrEqual(enterAt, 1, $"{side} zone heard the ball come in");
                Assert.AreEqual(enterAt + 1, firstStay, $"{side} zone's first Stay came the step after its Enter");
                Assert.That(stays, Is.InRange(5, 40), $"{side} zone's Stays stopped as the ball slept");
                Assert.Less(lastStay, ticks - 20, $"{side} zone heard no Stay once the ball slept");
                Assert.AreEqual(lastStay - firstStay + 1, stays, $"{side} zone's Stays came one a step");
            }
        }
    }
}
#endif
