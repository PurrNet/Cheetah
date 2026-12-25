// The Decks2D scene, played in Unity (Assets/Editor/DecksSetup2D.cs makes it):
// what code sets of a PlatformEffector2D, a collider's
// material taken from it, and what a body weighs as its colliders go and come, as Unity's own beside them have it.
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
    public class Decks2DTests
    {
        const string Scene = "Assets/Scenes/Decks2D.unity";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("DeckMasked"), "the Decks2D scene has its platforms (Assets/Editor/DecksSetup2D.cs)");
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
        public IEnumerator WhatCodeSetsGoesAsUnitysOwn()
        {
            var mine = GameObject.Find("Decker").GetComponent<Decker2D>();
            var theirs = GameObject.Find("UnityDecker").GetComponent<UnityDecker2D>();
            var names = new[] { "DeckHeld", "DeckLetThrough", "DeckRiser", "DeckClimber", "DeckSlider" };
            var at = new[] { 90, 200 };
            var (my, their) = (new Vector2[at.Length, names.Length], new Vector2[at.Length, names.Length]);
            // Where each side's bodies are at each of those steps of its own
            bool Seen()
            {
                for (var i = 0; i < at.Length; i++)
                    for (var c = 0; c < names.Length; c++)
                    {
                        if (mine.ticks <= at[i]) my[i, c] = GameObject.Find(names[c]).transform.position;
                        if (theirs.ticks <= at[i]) their[i, c] = GameObject.Find("Unity" + names[c]).transform.position - new Vector3(60, 0, 0);
                    }
                return mine.ticks > at[at.Length - 1] && theirs.ticks > at[at.Length - 1];
            }
            Time.captureDeltaTime = Time.fixedDeltaTime; // One step a frame, so each count is seen
            try
            {
                yield return Until(Seen, 60, "200 steps of each side");
            }
            finally
            {
                Time.captureDeltaTime = 0;
            }
            for (var i = 0; i < at.Length; i++)
                for (var c = 0; c < names.Length; c++)
                {
                    Debug.Log($"[measured] step {at[i]}, {names[c]}: the simulation's at {my[i, c]:0.000}, Unity's at {their[i, c]:0.000}");
                    Assert.AreEqual(their[i, c].y, my[i, c].y, 0.05f, $"{names[c]} is as high as Unity's own at step {at[i]}");
                    Assert.AreEqual(their[i, c].x, my[i, c].x, 0.15f, $"{names[c]} is where Unity's own is at step {at[i]}");
                }
            Assert.AreEqual((1, 1), (theirs.same, mine.same), "a collider's material is the one it was given, and no other of the same numbers");
            Assert.AreEqual(2.5f, my[1, 0].y, 0.05f, "the crate on Default rests on the platform its mask has");
            Assert.AreEqual(0.25f, my[1, 1].y, 0.05f, "...and the one on layer 4 falls through it");
            Assert.AreEqual(0.25f, my[0, 2].y, 0.05f, "Use One Way off stops what comes from under");
            Assert.AreEqual(2.5f, my[1, 2].y, 0.05f, "...and on again lets it through to land on it");
            Assert.AreEqual(0.25f, my[1, 3].y, 0.05f, "grouped, the body whose head is in the second box falls through the first");
            foreach (var (when, my1, their1) in new[]
            {
                ("both boxes on", mine.whole, theirs.whole), ("one off", mine.oneOff, theirs.oneOff),
                ("the other a trigger", mine.noneSolid, theirs.noneSolid), ("both back", mine.back, theirs.back)
            })
            {
                Debug.Log($"[measured] {when}: the simulation's {my1.x:0.000} kg about {my1.y:0.000}, inertia {my1.z:0.0000}; Unity's {their1.x:0.000} about {their1.y:0.000}, {their1.z:0.0000}");
                Assert.AreEqual(their1.x, my1.x, 0.001f, $"the body's mass, {when}");
                Assert.AreEqual(their1.y, my1.y, 0.001f, $"its center, {when}");
                Assert.AreEqual(their1.z, my1.z, 0.01f, $"its inertia, {when}");
            }
            Assert.AreEqual(-1, mine.oneOff.y, 0.001f, "one of two boxes off: the center is the other's");
            Assert.AreEqual(0, mine.back.y, 0.001f, "both back: between them");
        }
    }
}
#endif
