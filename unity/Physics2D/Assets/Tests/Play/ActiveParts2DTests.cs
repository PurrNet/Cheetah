// The ActiveParts2D scene, played in Unity (Assets/Editor/ActivePartsSetup2D.cs makes it): children whose colliders are
// part of the cart's PurrRigidbody2D above them, turned off and on by simulated code's `SetActive` on plain GameObject
// fields. While one is off its collider is out of the cart's body, as Unity takes it out of a Rigidbody2D, so the crate on
// it falls and the others rest; one whose collider is on a child of its own goes the same way.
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
    public class ActiveParts2DTests
    {
        const string Scene = "Assets/Scenes/ActiveParts2D.unity";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("StowCart"), "the ActiveParts2D scene has the cart (Assets/Editor/ActivePartsSetup2D.cs)");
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

        static void CratesAt(float cart, float lid, float pin, string when)
        {
            Assert.AreEqual(cart, GameObject.Find("StowCrate0").transform.position.y, 0.05f, "the cart's own crate, " + when);
            Assert.AreEqual(lid, GameObject.Find("StowCrate1").transform.position.y, 0.05f, "the lid's crate, " + when);
            Assert.AreEqual(pin, GameObject.Find("StowCrate2").transform.position.y, 0.05f, "the pin's crate, " + when);
        }

        [UnityTest]
        public IEnumerator AChildTurnedOffLeavesTheBodyAboveIt()
        {
            var stower = GameObject.Find("Stower").GetComponent<Stower2D>();
            var (lid, shelf) = (stower.lid, stower.shelf);
            yield return Until(() => stower.ticks >= 30, 30, "the 30th tick, before the lid goes off");
            Assert.Less(stower.ticks, 60, "the lid is on still");
            Assert.IsTrue(lid.activeSelf && shelf.activeSelf, "both are on");
            CratesAt(2.75f, 2.75f, 2.75f, "with both on");
            yield return Until(() => stower.ticks >= 125, 10, "the 125th tick, a second after the lid goes off");
            Assert.Less(stower.ticks, 140, "the lid is off still");
            Assert.IsFalse(lid.activeSelf, "Unity's lid is off, as the match's");
            Assert.IsTrue(shelf.activeSelf, "...and its shelf on");
            CratesAt(2.75f, 0.25f, 2.75f, "with the lid off");
            yield return Until(() => stower.ticks >= 205, 10, "the 205th tick, a second after the shelf goes off");
            Assert.IsTrue(lid.activeSelf, "the lid is on again");
            Assert.IsFalse(shelf.activeSelf, "...and the shelf off, the pin under it");
            CratesAt(2.75f, 0.25f, 0.25f, "with the shelf off");
        }
    }
}
#endif
