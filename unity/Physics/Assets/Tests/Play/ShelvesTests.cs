// The Shelves scene, played in Unity (Assets/Game/Jar.cs; the scene is Unity's own bytes, made by
// Assets/Editor/ShelvesSetup.cs): simulated objects under GameObjects with no script, which the match has the places of.
// Those GameObjects stay Unity's side's to move, turn off, take apart and destroy, and a match, which every machine has
// the same, doesn't follow: its objects stay where it has them, and are out of view in one that's off or destroyed. One
// the match itself moves goes, with all that's in it.
// The scene is not in Build Settings (the match starts in the Physics scene), so it is opened by its path, which an editor
// does and a player doesn't: these are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard.Tests
{
    public class ShelvesTests
    {
        const string Scene = "Assets/Scenes/Shelves.unity";

        PurrRunner runner;
        Transform rack, shelf, label, still, cart, sign;
        Jar jar;
        Caliper caliper;
        Lifter lifter;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            rack = GameObject.Find("Rack").transform;
            shelf = rack.Find("Shelf");
            label = shelf.Find("Label");
            still = shelf.Find("Still");
            jar = shelf.Find("Jar").GetComponent<Jar>();
            caliper = Object.FindAnyObjectByType<Caliper>();
            lifter = Object.FindAnyObjectByType<Lifter>();
            cart = lifter.transform.parent;
            sign = cart.Find("Sign");
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => jar.ticks > 2, "the match to tick the Jar");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        // Waits for `done`, by the clock
        static IEnumerator Until(Func<bool> done, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > 30) Assert.Fail($"Waited 30 seconds for {what}");
                yield return null;
            }
        }

        IEnumerator Ticks(int more)
        {
            var from = lifter.ticks;
            yield return Until(() => lifter.ticks >= from + more, $"{more} more ticks");
        }

        static void At(Vector3 is_, Vector3 wanted, string what) =>
            Assert.Less((is_ - wanted).magnitude, 1e-4f, $"{what}: at {is_.ToString("F5")}, not {wanted.ToString("F5")}");

        // Where the match has the one that doesn't move, and the one that rises
        void Placed(string when)
        {
            At(still.position, new Vector3(12, 2, 0), $"the Still {when}");
            At(still.lossyScale, new Vector3(2, 2, 2), $"the Still's size {when}");
            Assert.Less(Quaternion.Angle(still.rotation, Quaternion.Euler(0, 90, 0)), 0.01f, $"the Still's turn {when}");
            At(new Vector3(jar.transform.position.x, 0, jar.transform.position.z), new Vector3(10, 0, -2), $"the Jar {when}");
        }

        [UnityTest]
        public IEnumerator WhatOutsideCodeDoesToThemLeavesTheMatchsObjectsWhereTheyAre()
        {
            At(rack.position, new Vector3(10, 0, 0), "the Rack, which nothing moves");
            At(shelf.localPosition, new Vector3(0, 1, 0), "the Shelf");
            Placed("as its scene has it");

            rack.SetPositionAndRotation(new Vector3(10, 0, 50), Quaternion.identity);
            rack.localScale = Vector3.one;
            yield return Ticks(3);
            Placed("with the Rack moved, turned and sized by a script");
            At(rack.position, new Vector3(10, 0, 50), "the Rack stays where the script put it");
            At(label.position, new Vector3(10, 1, 50), "...with the Label in it");

            var high = jar.transform.position.y;
            yield return Ticks(5);
            Assert.Greater(jar.transform.position.y, high, "the Jar goes on rising");
            Placed("some ticks later");

            shelf.SetParent(null, false);
            yield return Ticks(3);
            Placed("with the Shelf taken out of the Rack");
            Assert.IsNull(shelf.parent, "the Shelf stays where the script put it");

            shelf.gameObject.SetActive(false);
            yield return Ticks(3);
            Assert.IsFalse(shelf.gameObject.activeSelf, "a Shelf that a script turned off stays off");
            Assert.IsFalse(still.gameObject.activeInHierarchy, "...and what's on it isn't seen");
            Assert.IsTrue(still.gameObject.activeSelf, "...though the match has it on");
            shelf.gameObject.SetActive(true);
            yield return Ticks(3);
            Assert.IsTrue(still.gameObject.activeInHierarchy, "on again, it is");
            Placed("on a Shelf turned on again");

            Object.Destroy(runner.gameObject);
            yield return null;
            yield return null;
            Assert.IsTrue(rack != null && rack.gameObject.activeSelf, "the Rack stays as the match ends");
            Assert.IsTrue(label != null && label.gameObject.activeInHierarchy, "...and so does the Label");
            LogAssert.NoUnexpectedReceived();
        }

        // A frame asks each of them once where it is, and what stands in one is placed again only as the answer is news
        [UnityTest]
        public IEnumerator OneLeftWhereItIsCostsWhatStandsInItNothing()
        {
            yield return Ticks(3);
            var placed = runner.StandsPlaced;
            int asked = runner.StandsAsked, frames = Time.frameCount;
            yield return Ticks(10);
            Assert.AreEqual(placed, runner.StandsPlaced, "nothing moved the Rack or the Shelf, so nothing in them is placed again");
            Assert.LessOrEqual(runner.StandsAsked - asked, 2 * (Time.frameCount - frames + 1), "the Shelf and the Cart are asked once a frame");
            Assert.Greater(jar.transform.position.y, 2f, "...and the Jar goes on rising");

            rack.position = new Vector3(10, 0, 50);
            yield return Ticks(3);
            Assert.Greater(runner.StandsPlaced, placed, "moved by a script, what's in it is placed again");
            Placed("with the Rack moved");
            placed = runner.StandsPlaced;
            yield return Ticks(10);
            Assert.AreEqual(placed, runner.StandsPlaced, "...once: it stays where the script put it");
            Placed("some ticks later");
        }

        [UnityTest]
        public IEnumerator TheyStayWhereTheMatchHasThemWhateverAScriptDoesWithTheShelf()
        {
            yield return Ticks(3);
            for (var i = 0; i < 20; i++)
            {
                rack.SetPositionAndRotation(new Vector3(10, i, 0), Quaternion.Euler(0, 90 + i * 7, 0));
                yield return null;
                yield return null;
                Placed($"with the Rack turned and lifted, {i}");
            }
            rack.SetPositionAndRotation(new Vector3(10, 0, 0), Quaternion.Euler(0, 90, 0));
            yield return Ticks(3);
            Placed("with the Rack put back");
            At(still.localPosition, new Vector3(0, 0, 1), "the Still under its Shelf");

            // Taken out by a script, into a hand that moves, and put back
            var hand = new GameObject("Hand").transform;
            hand.position = new Vector3(-5, 3, 2);
            still.SetParent(hand, false);
            for (var i = 0; i < 10; i++)
            {
                hand.SetPositionAndRotation(new Vector3(-5, 3, i), Quaternion.Euler(i * 9, 0, 0));
                yield return null;
                yield return null;
                Placed($"with the Still in a hand that moves, {i}");
            }
            Assert.AreSame(hand, still.parent, "the Still is in the hand, where the script put it");
            rack.position = new Vector3(10, 0, 9);
            yield return Ticks(3);
            Placed("with the Still in the hand, and the Rack moved");
            rack.position = new Vector3(10, 0, 0);
            still.SetParent(shelf, true);
            yield return Ticks(3);
            Placed("with the Still put back on its Shelf");
            rack.position = new Vector3(10, 0, 9);
            yield return Ticks(3);
            Placed("...and the Rack moved once more");
            rack.position = new Vector3(10, 0, 0);
            yield return Ticks(3);
            Placed("...and put back");

            // Taken out while it's off, when Unity says nothing of it to its scripts
            shelf.gameObject.SetActive(false);
            yield return Ticks(3);
            still.SetParent(hand, false);
            yield return Ticks(3);
            hand.position = new Vector3(8, 8, 8);
            yield return Ticks(3);
            Placed("taken out of a Shelf that is off");
            shelf.gameObject.SetActive(true);
            yield return Ticks(3);
            Placed("with its Shelf on again");

            // At the top of the scene, and then without the Shelf
            still.SetParent(null, false);
            yield return Ticks(3);
            Placed("with the Still at the top of the scene");
            LogAssert.Expect(LogType.Warning, new Regex("^Purr: something outside the match destroyed \"Rack/Shelf/Jar\" of .*Shelves\\.unity"));
            Object.Destroy(rack.gameObject);
            yield return Ticks(5);
            At(still.position, new Vector3(12, 2, 0), "the Still, taken out of a Rack that a script then destroyed");
            Object.Destroy(hand.gameObject);
            LogAssert.NoUnexpectedReceived();
        }

        [UnityTest]
        public IEnumerator TheCodeIsToldTheirPlacesUnderThem()
        {
            yield return Ticks(3);
            At(new Vector3(caliper.at.x, 0, caliper.at.z), new Vector3(1, 0, 0), "the Jar on its Shelf, as the match has it");
            Assert.Greater(caliper.at.y, 0f, "...risen");
            Assert.Less(Mathf.Abs(caliper.at.y - (jar.transform.position.y - 2f) / 2f), 0.03f, "...by half of what it rose in the world");
        }

        [UnityTest]
        public IEnumerator OneTheMatchMovesGoesWithAllInIt()
        {
            Assert.Less(lifter.ticks, 25, "the Lifter lifts its Cart later");
            At(cart.position, new Vector3(0, 0, 20), "the Cart before");
            yield return Until(() => lifter.ticks > 33, "the Lifter to lift its Cart");
            At(cart.position, new Vector3(0, 1, 20), "the Cart after");
            At(sign.position, new Vector3(1, 1, 20), "...with the Sign in it");
            At(lifter.transform.position, new Vector3(0, 3, 20), "...and the Lifter");
            At(lifter.at, new Vector3(0, 3, 20), "...as the match has it");
            Assert.AreSame(cart, lifter.transform.parent, "...which is still in it");
            LogAssert.NoUnexpectedReceived();
        }

        [UnityTest]
        public IEnumerator OneThatAScriptDestroysIsGoneWithAllInIt()
        {
            var said = new Regex("^Purr: something outside the match destroyed \"Rack/Shelf/(Jar|Still)\" of .*Shelves\\.unity");
            LogAssert.Expect(LogType.Warning, said);
            LogAssert.Expect(LogType.Warning, said);
            Object.Destroy(rack.gameObject);
            yield return Ticks(5);
            Assert.IsTrue(rack == null && label == null, "the Rack is gone, and the Label");
            Assert.IsTrue(runner.running, "the match goes on");
            Assert.IsTrue(still == null && jar == null, "what stood on it is gone from view with it");
            Assert.IsNull(GameObject.Find("Still"), "...and isn't made again");
            Assert.IsNull(GameObject.Find("Jar"), "...nor is the Jar");
            LogAssert.NoUnexpectedReceived();
        }
    }
}
#endif
