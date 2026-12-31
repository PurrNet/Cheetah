// The Pieces2D scene, played in Unity (Assets/Editor/PiecesSetup2D.cs makes it): a collider that is
// several shapes in the simulation is one to what touches it, as Unity's own beside it is. A box that slides along a
// polygon that isn't convex or an edge of several segments is told once that it came to it and once that it left it, one
// that goes through such a trigger the same, and one that rests on two pieces of a collider or on several tiles, which are
// then turned off or which it then passes through, is told once that it left them. A Stay comes each step between the two.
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
    public class Pieces2DTests
    {
        const string Scene = "Assets/Scenes/Pieces2D.unity";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("PieceComb"), "the Pieces2D scene has the comb's box (Assets/Editor/PiecesSetup2D.cs)");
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

        static Slider2D Simulated(string name) => GameObject.Find(name).GetComponent<Slider2D>();
        static UnitySlider2D Unitys(string name) => GameObject.Find("Unity" + name).GetComponent<UnitySlider2D>();

        [UnityTest]
        public IEnumerator AColliderOfSeveralPiecesIsTouchedAndLeftOnceAsUnitysOwnIs()
        {
            // Both sides 110 steps on: each slider has long left what it was on
            yield return Until(() => GameObject.Find("PieceComb") != null && Simulated("PieceComb") != null && Simulated("PieceComb").ticks >= 110
                                     && Unitys("PieceComb").ticks >= 110, 60, "110 steps of each side");
            foreach (var name in new[] { "PieceComb", "PieceEdge", "PieceTiles", "PieceZone", "PieceOff", "PiecePast" })
            {
                var (mine, theirs) = (Simulated(name), Unitys(name));
                Debug.Log($"[measured] {name}: told {mine.enters} Enter, {mine.exits} Exit, {mine.stays} Stay with {mine.gaps} gaps, at most {mine.most} contacts; as " +
                          $"a trigger {mine.zoneEnters}, {mine.zoneExits}, {mine.zoneStays}. Unity's {theirs.enters}, {theirs.exits}, {theirs.stays} with {theirs.gaps}, " +
                          $"{theirs.most}; {theirs.zoneEnters}, {theirs.zoneExits}, {theirs.zoneStays}");
            }
            foreach (var name in new[] { "PieceComb", "PieceEdge", "PieceTiles", "PieceOff", "PiecePast" })
            {
                var (mine, theirs) = (Simulated(name), Unitys(name));
                Assert.AreEqual((1, 1, 0), (theirs.enters, theirs.exits, theirs.gaps), $"Unity's {name} is told once that it came and once that it left");
                Assert.AreEqual((1, 1, 0), (mine.enters, mine.exits, mine.gaps), $"{name} is told once that it came and once that it left, as Unity's is");
                Assert.AreEqual((0, 0), (mine.zoneEnters, mine.zoneExits), $"{name} meets no trigger");
                Assert.AreEqual(theirs.stays, mine.stays, 5, $"{name} is told of its touch as long as Unity's is, once a step");
                Assert.IsTrue(mine.touching && theirs.touching, $"{name} touches what it's on at step 29, whichever piece is under it");
            }
            var (zone, unitysZone) = (Simulated("PieceZone"), Unitys("PieceZone"));
            Assert.AreEqual((1, 1), (unitysZone.zoneEnters, unitysZone.zoneExits), "Unity's trigger is come to and left once");
            Assert.AreEqual((1, 1), (zone.zoneEnters, zone.zoneExits), "a trigger of several pieces is come to and left once, as Unity's is");
            Assert.AreEqual(0, zone.enters + zone.exits, "...and stops nothing");
            Assert.AreEqual(unitysZone.zoneStays, zone.zoneStays, 3, "...with a Stay for each step in it");
            Assert.AreEqual(Unitys("PieceOff").most, Simulated("PieceOff").most, "a box on two pieces is handed the contacts of both");
        }
    }
}
#endif
