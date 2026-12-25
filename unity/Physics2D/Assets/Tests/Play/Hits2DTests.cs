// The Hits2D scene, played in Unity (Assets/Editor/HitsSetup2D.cs makes it): scripts
// on child colliders' objects hear what Unity's own beside them hear. The simulation's objects have a Hearer2D, the
// twins that UnityOnlyPhysics keeps Unity's a UnityHearer2D, and each pair counts the same trigger messages and hears a
// collision on the same objects: the Edge, a trigger under a kinematic Carrier, and the Carrier hear the ball pass
// through, once each way; the Boot, a solid box under a Hiker, hears the Zone's trigger it falls through and its
// landing, as the Hiker does. How many times a landing body is heard landing is the solvers', so collisions are held
// to heard or not: Unity sends one OnCollisionEnter2D a pair of colliders, and as the Hiker comes down at 9 meters a
// second its own box, still 0.12 above the floor, touches it for a step (its contacts reach ahead of a fast body) and
// parts the next, an enter and an exit the simulation's Box2D has not (measured on 6000.0.85f2; UnityHearer2D logs
// each of Unity's collisions with its step and colliders).
// The scene is not in Build Settings (the match starts in the Physics2D scene), so it is opened by its path, which an
// editor does and a player doesn't: an editor's test.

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
    public class Hits2DTests
    {
        const string Scene = "Assets/Scenes/Hits2D.unity";
        static readonly string[] Hearing = { "Carrier", "Edge", "HitBall", "Hiker", "Boot" };

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("Boot"), "the Hits2D scene has the Boot (Assets/Editor/HitsSetup2D.cs)");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            // As Play does for a scene with simulated classes (PurrIdentities.RunnerForOpenScenes)
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(GameObject.Find("Hiker")) && Shown(GameObject.Find("Carrier")), 30, "the match to show the Hiker and the Carrier");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static bool Shown(GameObject item) => item != null && item.TryGetComponent<PurrEntity>(out var view) && view.showing;

        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        static Hearer2D Simulated(string name) => GameObject.Find(name).GetComponent<Hearer2D>();
        static UnityHearer2D Unitys(string name) => GameObject.Find("Unity" + name).GetComponent<UnityHearer2D>();

        // Each object's script hears as many of each trigger's message as Unity's own twin's, and a collision where it does
        [UnityTest]
        public IEnumerator AChildCollidersScriptHearsWhatUnitysOwnHears()
        {
            yield return Until(() => Simulated("Hiker").collisionEnters > 0 && Simulated("HitBall").collisionEnters > 0
                                     && Unitys("Hiker").collisionEnters > 0 && Unitys("HitBall").collisionEnters > 0,
                20, "the ball and the Hiker to land, the simulation's and Unity's");
            var landed = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= landed + 20, 10, "twenty ticks after they land");
            foreach (var name in Hearing)
            {
                var mine = Simulated(name);
                var theirs = Unitys(name);
                Debug.Log($"[measured] {name} (2D): the simulation's triggers {mine.triggerEnters} in, {mine.triggerExits} out, collisions {mine.collisionEnters} in, {mine.collisionExits} out; " +
                          $"Unity's own {theirs.triggerEnters} in, {theirs.triggerExits} out, collisions {theirs.collisionEnters} in, {theirs.collisionExits} out");
                Assert.AreEqual(theirs.triggerEnters, mine.triggerEnters, $"{name} heard OnTriggerEnter2D as often as Unity's own");
                Assert.AreEqual(theirs.triggerExits, mine.triggerExits, $"{name} heard OnTriggerExit2D as often as Unity's own");
                Assert.AreEqual(theirs.collisionEnters > 0, mine.collisionEnters > 0, $"{name} heard OnCollisionEnter2D if Unity's own did");
            }
            Assert.AreEqual(1, Simulated("Edge").triggerEnters, "the Edge, a child trigger, heard the ball come in once");
            Assert.AreEqual(1, Simulated("Edge").triggerExits, "...and leave once");
            Assert.AreEqual(1, Simulated("Carrier").triggerEnters, "the Carrier, its body's object, heard it too");
            Assert.AreEqual(1, Simulated("Boot").triggerEnters, "the Boot, a solid child, heard the Zone's trigger");
            Assert.AreEqual(1, Simulated("Boot").collisionEnters, "...and its landing, which Unity's 2D physics sends the child's object too");
            Assert.AreEqual(2, Simulated("Hiker").triggerEnters, "the Hiker heard the Zone's trigger, as its Boot and its own box came in");
            Assert.AreEqual(1, Simulated("Hiker").collisionEnters, "...and the Boot land");
        }
    }
}
#endif
