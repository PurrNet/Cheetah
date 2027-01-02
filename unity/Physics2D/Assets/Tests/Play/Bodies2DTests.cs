// The Bodies2D scene, played in Unity (Assets/Editor/Bodies2DSetup.cs makes it): objects
// whose body is the package's PurrRigidbody2D, with Unity's 2D colliders and no Rigidbody2D of Unity's, held by the
// package's 2D joints. purr bakes each into the Box2D package's Body and joints as it does Unity's, the simulation's
// physics moves it, and Unity's own has no body for it: a Stone with no script falls onto the floor and rests; the
// game's own code pushes and turns a disc through GetComponent<PurrRigidbody2D>() (Puck2D); a ball swings on a
// PurrHingeJoint2D; two boxes fall as one on a PurrFixedJoint2D; and a doll's limb hangs from its prefab's root, placed
// and spawned. The scene is not in Build Settings (the match
// starts in the Physics2D scene), so it is opened by its path, which an editor does and a player doesn't: these are an
// editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard2D.Tests
{
    public class Bodies2DTests
    {
        const string Scene = "Assets/Scenes/Bodies2D.unity";

        PurrRunner runner;
        GameObject floor, stone, puck, swing, welded, weldedTo;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            floor = GameObject.Find("Floor");
            stone = GameObject.Find("Stone");
            puck = GameObject.Find("Puck");
            swing = GameObject.Find("Swing");
            welded = GameObject.Find("Welded");
            weldedTo = GameObject.Find("WeldedTo");
            Assert.IsNotNull(weldedTo, "the Bodies2D scene has the welded boxes (Assets/Editor/Bodies2DSetup.cs)");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            // As Play does for a scene with simulated classes (PurrIdentities.RunnerForOpenScenes)
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(floor) && Shown(stone) && Shown(puck) && Shown(swing) && Shown(welded) && Shown(weldedTo), 30,
                               "the match to show the floor, the stone, the puck, the swing and the welded boxes");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static bool Shown(GameObject item) => item.TryGetComponent<PurrEntity>(out var view) && view.showing;

        static PurrEntityId IdOf(GameObject item) => item.GetComponent<PurrEntity>().entity.id;

        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        // Waits until `item` stays within a millimeter of where it is for half a second, by the clock
        static IEnumerator Resting(GameObject item, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            var at = item.transform.position;
            var still = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - still < 0.5f)
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what} to come to rest; it's at {item.transform.position}");
                yield return null;
                if (Vector3.Distance(at, item.transform.position) > 1e-3f)
                {
                    at = item.transform.position;
                    still = Time.realtimeSinceStartup;
                }
            }
        }

        // No object of the scene has a Rigidbody2D or a joint of Unity's, before the match or in it: the stone, with a
        // CircleCollider2D, a PurrRigidbody2D and no script, is an entity whose body the simulation's physics drops onto
        // the floor's BoxCollider2D, where it rests half a meter up
        [UnityTest]
        public IEnumerator AnObjectWithAPurrRigidbody2DFallsByTheSimulationsPhysicsAndHasNoRigidbody2DOfUnitys()
        {
            Assert.IsEmpty(SceneObjects.All<Rigidbody2D>(true).Select(r => r.name).ToList(), "no object of the scene has a Rigidbody2D of Unity's, and the runner adds none");
            Assert.IsEmpty(SceneObjects.All<Joint2D>(true).Select(j => j.name).ToList(), "...nor a joint of Unity's");
            Assert.IsNotNull(stone.GetComponent<PurrRigidbody2D>());
            Assert.Less(stone.transform.position.y, 5.01f, "the stone starts where the scene has it, 5 meters up");
            yield return Until(() => stone.transform.position.y < 3, 20, "the stone to fall 2 meters");
            yield return Resting(stone, 20, "the stone");
            Assert.AreEqual(0.5f, stone.transform.position.y, 0.02f, "a stone a meter across rests with its center half a meter above the floor");
            Assert.AreEqual(0f, stone.transform.position.x, 1e-3f);
            Assert.IsEmpty(SceneObjects.All<Rigidbody2D>(true).Select(r => r.name).ToList());
        }

        // The game's own code pushes and turns a disc through its PurrRigidbody2D (Puck2D: GetComponent<PurrRigidbody2D>()
        // is the body purr baked from the object's): 4 at once on a disc of 2 kilograms that has no gravity is 2 meters
        // a second along x, and 1 at once about a disc a meter across, whose inertia is 2 (0.5 x 0.5) / 2, is 4 radians
        // a second, which its code reads in degrees in the tick after the push, with the Inspector's mass. Unity adds
        // a PurrRigidbody2D with the class, and not its own Rigidbody2D: the post-processor marks it
        // [RequireComponent(typeof(PurrRigidbody2D))], from what its code names
        [UnityTest]
        public IEnumerator TheGamesCodePushesAndTurnsADiscThroughItsPurrRigidbody2D()
        {
            var code = puck.GetComponent<Puck2D>();
            var required = typeof(Puck2D).GetCustomAttributes(typeof(RequireComponent), true).Cast<RequireComponent>().Select(r => r.m_Type0).ToList();
            CollectionAssert.Contains(required, typeof(PurrRigidbody2D), "the post-processor marks Puck2D [RequireComponent(typeof(PurrRigidbody2D))]");
            CollectionAssert.DoesNotContain(required, typeof(Rigidbody2D), "...and asks for no Rigidbody2D of Unity's");
            Assert.IsNull(puck.GetComponent<Rigidbody2D>());
            var from = puck.transform.position;
            Assert.AreEqual(0f, code.velocity.magnitude, 1e-6f, "the disc floats where it is: its PurrRigidbody2D has no gravity");
            Assert.IsTrue(runner.SendCommand("Yard2D.Puck2D_Kick", IdOf(puck), new object[] { new Vector2(4, 0), 1f }));
            yield return Until(() => code.kicks == 1, 10, "the disc's code to give the push and the twist");
            // A frame shows a float field blended between two ticks, as it does a place: from two ticks after the one
            // that pushed, both ticks of the blend hold what the push gave
            var pushed = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= pushed + 2, 10, "two ticks after the push");
            Assert.AreEqual(2f, code.weight, 1e-6f, "the Inspector's 2 kilograms");
            Assert.AreEqual(2f, code.velocity.x, 1e-4f, "4 at once over 2 kilograms");
            Assert.AreEqual(0f, code.velocity.y, 1e-4f, "no gravity");
            Assert.AreEqual(4 * Mathf.Rad2Deg, code.spin, 0.01f, "1 at once over the inertia, 1/4, is 4 radians a second, read in degrees");
            yield return Until(() => puck.transform.position.x > from.x + 1, 10, "the disc to go a meter along x");
            Assert.AreEqual(from.y, puck.transform.position.y, 1e-3f, "the disc goes along x alone");
        }

        // The Swing has a PurrHingeJoint2D, which brought the PurrRigidbody2D it requires. Its ball, a meter right of
        // its pivot, swings down through the bottom and up the other side nearly as high, its arm as long throughout
        [UnityTest]
        public IEnumerator ABallSwingsOnAPurrHingeJoint2D()
        {
            Assert.IsNotNull(swing.GetComponent<PurrRigidbody2D>(), "the joint requires its object's PurrRigidbody2D, which Unity added with it");
            CollectionAssert.Contains(typeof(PurrHingeJoint2D).GetCustomAttributes(typeof(RequireComponent), true).Cast<RequireComponent>().Select(r => r.m_Type0).ToList(), typeof(PurrRigidbody2D));
            var pivot = new Vector3(5, 8, 0);
            float end = 0, lowest = 0, longest = 0;
            var started = Time.realtimeSinceStartup;
            // Until it has swung left of its pivot and back right of it
            while (!(end < -0.8f && swing.transform.position.x > pivot.x + 0.5f))
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"the swing didn't go there and back in 20 seconds: it's at {swing.transform.position}");
                yield return null;
                var at = swing.transform.position;
                end = Mathf.Min(end, at.x - pivot.x);
                lowest = Mathf.Min(lowest, at.y - pivot.y);
                longest = Mathf.Max(longest, Mathf.Abs(Vector3.Distance(at, pivot) - 1));
            }
            Assert.Less(longest, 0.02f, "the hinge keeps the ball on its arm");
            Assert.AreEqual(-1f, lowest, 0.05f, "it swings through the bottom, a meter under its pivot");
        }

        // Plain C# (this test) reads the swing's PurrRigidbody2D and PurrHingeJoint2D as the frame has them: the body's
        // speed while it swings, where it is, and the hinge's angle, the world's end turned from the ball's (so the ball's
        // turn the other way), its speed and what it holds the ball by
        [UnityTest]
        public IEnumerator PlainCSharpReadsTheSwingsBodyAndHingeAsTheMatchHasThem()
        {
            var body = swing.GetComponent<PurrRigidbody2D>();
            var hinge = swing.GetComponent<PurrHingeJoint2D>();
            var pivot = new Vector2(5, 8);
            float fastest = 0, held = 0, furthest = 0, apart = 0, spinApart = 0, aside = 0;
            var started = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - started < 3)
            {
                yield return null;
                fastest = Mathf.Max(fastest, body.linearVelocity.magnitude);
                held = Mathf.Max(held, hinge.reactionForce.magnitude);
                furthest = Mathf.Max(furthest, Mathf.Abs(hinge.jointAngle));
                apart = Mathf.Max(apart, Mathf.Abs(Mathf.DeltaAngle(hinge.jointAngle, -body.rotation)));
                spinApart = Mathf.Max(spinApart, Mathf.Abs(hinge.jointSpeed + body.angularVelocity));
                // The ball is on its arm from the pivot, turned as the body is
                var arm = body.position - pivot;
                aside = Mathf.Max(aside, Mathf.Abs(Mathf.DeltaAngle(Mathf.Atan2(arm.y, arm.x) * Mathf.Rad2Deg, body.rotation)));
            }
            Assert.Greater(fastest, 1f, "linearVelocity is the match's body's, which swings (a read of zero is the Inspector's)");
            Assert.Greater(furthest, 30f, "jointAngle is the match's hinge's, which turns as the ball swings");
            Assert.Less(apart, 0.01f, "...the world's end's turn from the ball's: the ball's rotation the other way");
            Assert.Less(spinApart, 0.01f, "jointSpeed is the ball's angularVelocity the other way");
            Assert.Less(aside, 1f, "position and rotation are the match's body's, on its arm from the pivot");
            Assert.Greater(held, 1f, "reactionForce is what the hinge held the ball by over the step");

            // What a read costs plain C# in a frame: 10,000 of each, the least of five frames, timed by the clock
            var clock = new System.Diagnostics.Stopwatch();
            double Least(Func<float> read)
            {
                var least = double.MaxValue;
                var sum = 0f;
                for (var frame = 0; frame < 5; frame++)
                {
                    clock.Restart();
                    for (var i = 0; i < 10000; i++) sum += read();
                    clock.Stop();
                    least = System.Math.Min(least, clock.Elapsed.TotalMilliseconds * 1e6 / 10000);
                }
                return sum == float.MaxValue ? 0 : least; // (sum kept, so no read is left out)
            }
            var velocity = Least(() => body.linearVelocity.x);
            var angle = Least(() => hinge.jointAngle);
            var force = Least(() => hinge.reactionForce.x);
            Debug.Log($"[measured] plain C#'s reads, Unity {Application.unityVersion}: PurrRigidbody2D.linearVelocity {velocity:F0} ns, PurrHingeJoint2D.jointAngle {angle:F0} ns, reactionForce {force:F0} ns a read (the least of five frames of 10,000)");
        }

        // Two boxes whose bodies are PurrRigidbody2Ds, the second welded to the first by a PurrFixedJoint2D whose
        // Connected Rigid Body the Inspector gave it, fall onto the floor as one: 1.5 meters apart throughout, and at
        // rest side by side
        [UnityTest]
        public IEnumerator TwoBoxesFallAsOneOnAPurrFixedJoint2D()
        {
            Assert.AreSame(welded.GetComponent<PurrRigidbody2D>(), weldedTo.GetComponent<PurrFixedJoint2D>().connectedBody);
            var widest = 0f;
            var started = Time.realtimeSinceStartup;
            while (welded.transform.position.y > 0.6f)
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"the welded boxes didn't fall in 20 seconds: they're at {welded.transform.position} and {weldedTo.transform.position}");
                yield return null;
                widest = Mathf.Max(widest, Mathf.Abs(Vector3.Distance(welded.transform.position, weldedTo.transform.position) - 1.5f));
            }
            yield return Resting(welded, 20, "the first box");
            yield return Resting(weldedTo, 20, "the second box");
            widest = Mathf.Max(widest, Mathf.Abs(Vector3.Distance(welded.transform.position, weldedTo.transform.position) - 1.5f));
            Assert.Less(widest, 0.02f, "the weld keeps the boxes 1.5 meters apart, falling and at rest");
            Assert.AreEqual(0.5f, welded.transform.position.y, 0.02f, "a box a meter across rests with its center half a meter above the floor");
            Assert.AreEqual(0.5f, weldedTo.transform.position.y, 0.02f);
        }

        // A doll's limb is on a PurrHingeJoint2D to the body of its prefab's root. In the one placed in the scene and in the
        // one code spawns (DollMaker2D) its own code has the hinge in every tick (Limb2D), connected to the root's body, and
        // it swings about the root, its arm as long throughout
        [UnityTest]
        public IEnumerator ALimbHangsFromTheRootOfItsPrefab([Values("PlacedDoll", "Doll2D(Clone)")] string name)
        {
            yield return Until(() => GameObject.Find(name) is GameObject shown && Shown(shown), 20, $"the match to show {name}");
            var root = GameObject.Find(name).transform;
            var limb = root.GetComponentInChildren<Limb2D>();
            float lowest = 0, longest = 0;
            var started = Time.realtimeSinceStartup;
            while (limb.transform.position.x > root.position.x - 0.5f)
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"{name}'s limb didn't swing past its root in 20 seconds: it's at {limb.transform.position}, the root at {root.position}");
                yield return null;
                var arm = limb.transform.position - root.position;
                lowest = Mathf.Min(lowest, arm.y);
                longest = Mathf.Max(longest, Mathf.Abs(arm.magnitude - 1));
            }
            Assert.Less(longest, 0.02f, "the hinge keeps the limb on its arm");
            Assert.AreEqual(-1f, lowest, 0.05f, "it swings through the bottom, a meter under its root");
            Assert.Greater(limb.ticks, 0);
            Assert.AreEqual(limb.ticks, limb.held, "its code has its hinge, connected to the root's body, in every tick");
        }
    }
}
#endif
