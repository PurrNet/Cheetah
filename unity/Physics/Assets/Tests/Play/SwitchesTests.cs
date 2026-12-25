// The Switches scene, played in Unity (Assets/Editor/SwitchesSetup.cs makes it): the
// colliders of objects with no simulated class, changed by another's code through its Inspector's fields, go as Unity's
// own beside them do. A crate rests on each at the 59th step, two of them off until the 5th; at the 99th the one over
// the wall's second collider is on the floor and the others are not; at the 170th the one over its first is too.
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

namespace Yard.Tests
{
    public class SwitchesTests
    {
        const string Scene = "Assets/Scenes/Switches.unity";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("SwitchWall"), "the Switches scene has the wall (Assets/Editor/SwitchesSetup.cs)");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            runner.physicsMirror = PhysicsMirror.WhenAsked;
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
        public IEnumerator AnotherObjectsCollidersGoAsUnitysOwnDo()
        {
            var mine = GameObject.Find("Shutter").GetComponent<Shutter>();
            var theirs = GameObject.Find("UnityShutter").GetComponent<UnityShutter>();
            var at = new[] { 59, 99, 170 };
            const int crates = 4;
            var (my, their) = (new float[at.Length, crates], new float[at.Length, crates]);
            // How high each side's crates are at each of those steps of its own
            bool Seen()
            {
                for (var i = 0; i < at.Length; i++)
                    for (var c = 0; c < crates; c++)
                    {
                        if (mine.ticks <= at[i]) my[i, c] = GameObject.Find("SwitchCrate" + c).transform.position.y;
                        if (theirs.ticks <= at[i]) their[i, c] = GameObject.Find("UnitySwitchCrate" + c).transform.position.y;
                    }
                return mine.ticks > at[at.Length - 1] && theirs.ticks > at[at.Length - 1];
            }
            Time.captureDeltaTime = Time.fixedDeltaTime; // One step a frame, so each count is seen
            try
            {
                yield return Until(Seen, 60, "170 steps of each side");
            }
            finally
            {
                Time.captureDeltaTime = 0;
            }
            for (var i = 0; i < at.Length; i++)
                for (var c = 0; c < crates; c++)
                {
                    Debug.Log($"[measured] step {at[i]}, crate {c}: the simulation's at {my[i, c]:0.000}, Unity's at {their[i, c]:0.000}");
                    Assert.AreEqual(their[i, c], my[i, c], 0.05f, $"crate {c} is where Unity's own is at step {at[i]}");
                }
            for (var c = 0; c < crates; c++) Assert.AreEqual(2.75f, my[0, c], 0.05f, $"crate {c} rests at step 59");
            Assert.AreEqual(2.75f, my[1, 0], 0.05f, "the wall's first collider holds its crate as its second goes");
            Assert.AreEqual(0.25f, my[1, 1], 0.05f, "...whose crate falls");
            Assert.AreEqual(0.25f, my[2, 0], 0.05f, "the first made a trigger lets its crate fall");
            Assert.AreEqual(2.75f, my[2, 2], 0.05f, "...and not the child's");
            Assert.AreEqual(theirs.found, mine.found, "as many of the wall's colliders are on as of Unity's");
            Assert.AreEqual(2, mine.found, "the wall's first and its child's");
            Assert.IsFalse(mine.shut || theirs.shut, "the second is off, as each side's code reads");
            // The mirror has each of Unity's colliders as the match's: the wall's first a trigger, its second off, the
            // child's and the slab's on
            var wall = GameObject.Find("SwitchWall").GetComponents<BoxCollider>();
            Assert.IsTrue(wall[0].isTrigger && wall[0].enabled, "the mirror has the wall's first a trigger");
            Assert.IsFalse(wall[1].enabled || wall[1].isTrigger, "...its second off");
            Assert.IsTrue(GameObject.Find("SwitchKnob").GetComponent<Collider>().enabled, "...the child's on");
            Assert.IsTrue(GameObject.Find("SwitchSlab").GetComponent<Collider>().enabled, "...the slab's on");
        }
    }
}
#endif
