// The Bodies scene, played in Unity (Assets/Editor/BodiesSetup.cs makes it): objects whose
// body is the package's PurrRigidbody, with Unity's colliders and no Rigidbody of Unity's. purr bakes each into the
// Box3D package's Body as it does Unity's Rigidbody, the simulation's physics moves it, and Unity's own has no body for
// it: a Stone with no script falls onto the floor and rests; a plain script reads the match's body through the
// component each frame (Dial) and can't push it; the game's own code passes a bound body to a helper that pushes it
// (Puck), and pulls another's through a PurrRigidbody the Inspector gave it (Leash). The package's joints hold such
// bodies as Unity's hold Unity's: a ball swings on a PurrHingeJoint, two boxes fall as one
// on a PurrFixedJoint, and a wheel's own code turns its PurrHingeJoint's motor on. The scene is not in Build Settings
// (the match starts in the Physics scene), so it is opened by its path, which an editor does and a player doesn't:
// these are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard.Tests
{
    public class BodiesTests
    {
        const string Scene = "Assets/Scenes/Bodies.unity";

        PurrRunner runner;
        GameObject floor, stone, puck, towed, leash, swing, welded, weldedTo, wheel;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            floor = GameObject.Find("Floor");
            stone = GameObject.Find("Stone");
            puck = GameObject.Find("Puck");
            towed = GameObject.Find("Towed");
            leash = GameObject.Find("Leash");
            swing = GameObject.Find("Swing");
            welded = GameObject.Find("Welded");
            weldedTo = GameObject.Find("WeldedTo");
            wheel = GameObject.Find("Wheel");
            Assert.IsNotNull(wheel, "the Bodies scene has the Wheel (Assets/Editor/BodiesSetup.cs)");
            Assert.IsNotNull(stone, "the Bodies scene has the Stone (Assets/Editor/BodiesSetup.cs)");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            // As Play does for a scene with simulated classes (PurrIdentities.RunnerForOpenScenes)
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(floor) && Shown(stone) && Shown(puck) && Shown(towed) && Shown(leash) && Shown(swing) && Shown(welded) && Shown(weldedTo) && Shown(wheel), 30,
                               "the match to show the floor, the stone, the puck, the towed ball, the leash, the swing, the welded boxes and the wheel");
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

        // No object of the scene has a Rigidbody of Unity's, before the match or in it: the stone, with a SphereCollider,
        // a PurrRigidbody and no script, is an entity whose body the simulation's physics drops onto the floor's
        // BoxCollider, where it rests half a meter up
        [UnityTest]
        public IEnumerator AnObjectWithAPurrRigidbodyFallsByTheSimulationsPhysicsAndHasNoRigidbodyOfUnitys()
        {
            Assert.IsEmpty(SceneObjects.All<Rigidbody>(true).Select(r => r.name).ToList(), "no object of the scene has a Rigidbody of Unity's, and the runner adds none");
            Assert.IsNotNull(stone.GetComponent<PurrRigidbody>());
            Assert.Less(stone.transform.position.y, 5.01f, "the stone starts where the scene has it, 5 meters up");
            yield return Until(() => stone.transform.position.y < 3, 20, "the stone to fall 2 meters");
            yield return Resting(stone, 20, "the stone");
            Assert.AreEqual(0.5f, stone.transform.position.y, 0.01f, "a stone a meter across rests with its center half a meter above the floor");
            Assert.AreEqual(0f, stone.transform.position.x, 1e-3f);
            Assert.AreEqual(0f, stone.transform.position.z, 1e-3f);
            Assert.IsEmpty(SceneObjects.All<Rigidbody>(true).Select(r => r.name).ToList());
        }

        [UnityTest]
        public IEnumerator StaticBindingsSelectEachBodyOnce()
        {
            var bare = stone.GetComponent<PurrRigidbody>();
            var paired = puck.GetComponent<PurrRigidbody>();
            var code = puck.GetComponent<Puck>();
            int stones = 0, pucks = 0;
            Dial.onBody = body =>
            {
                if (body == bare) stones++;
                if (body == paired) pucks++;
            };
            try
            {
                yield return Until(() => stones > 0 && pucks > 0 && code.spawnMass > 0, 10, "the static view and spawn event to read both bodies");
                Assert.AreEqual(paired.mass, code.spawnMass, 1e-5f);
                stones = pucks = 0;
                yield return null;
                Assert.AreEqual(1, stones, "one view call for the body without an identity");
                Assert.AreEqual(1, pucks, "one view call for the body with an identity");
            }
            finally
            {
                Dial.onBody = null;
            }
        }

        // A plain script's reads of the stone's PurrRigidbody (Dial, each frame) are the match's body as the frame has
        // it: falling, a velocity down and a place where the frame shows the stone; at rest, asleep and still
        [UnityTest]
        public IEnumerator PlainCodeReadsThePurrRigidbodyAsTheMatchHasIt()
        {
            var dial = GameObject.Find("Dial")?.GetComponent<Dial>();
            Assert.IsNotNull(dial, "the Bodies scene has a Dial watching the stone (Assets/Editor/BodiesSetup.cs)");
            Assert.AreSame(stone.GetComponent<PurrRigidbody>(), dial.watched);
            yield return Until(() => dial.speed.y < -2, 20, "the dial to read the stone falling faster than 2 meters a second");
            Assert.IsFalse(dial.kinematic, "the dial reads the match's body, which isn't kinematic");
            Assert.AreEqual(1f, dial.mass, 1e-6f, "...and its mass, the component's 1 kilogram");
            Assert.AreEqual(stone.transform.position.y, dial.at.y, 0.5f, "the dial reads the stone's place where the frame shows it, give or take a tick");
            Assert.AreEqual(0f, dial.at.x, 1e-3f);
            yield return Resting(stone, 20, "the stone");
            yield return Until(() => dial.asleep, 10, "the dial to read the resting stone asleep");
            Assert.AreEqual(0f, dial.speed.magnitude, 1e-3f, "asleep, the stone is still");
            Assert.AreEqual(0.5f, dial.at.y, 0.01f, "...on the floor");
            Assert.Greater(dial.fastest, 5f, "the dial read the fall's speed, which a 4.5 meter fall by gravity of 12 makes 10 meters a second");
        }

        // A plain script's push of the simulated stone (Dial.Shove, AddForce) is left undone, as on every machine, and
        // said once in the game, about the stone's PurrRigidbody, with what to write instead: the stone rests where it is
        [UnityTest]
        public IEnumerator PlainCodeCantPushAPurrRigidbodyTheMatchHas()
        {
            var dial = GameObject.Find("Dial").GetComponent<Dial>();
            yield return Resting(stone, 20, "the stone");
            var at = stone.transform.position;
            LogAssert.Expect(LogType.Error, new Regex(@"^Plain C# can't call AddForce on Stone's PurrRigidbody, which simulated physics moves\..*\[Simulate\] method.*GetComponent<PurrRigidbody>\(\)"));
            dial.Shove();
            dial.Shove();
            for (var i = 0; i < 20; i++) yield return null;
            Assert.AreEqual(at.y, stone.transform.position.y, 1e-3f, "the stone stays at rest: an impulse of 50 up would have thrown it");
            LogAssert.NoUnexpectedReceived();
        }

        // The game's own code pushes a ball through its PurrRigidbody (Puck: GetComponent<PurrRigidbody>() is the body
        // purr baked from the object's): 4 at once on a ball of 2 kilograms that uses no gravity is 2 meters a second
        // along x, which the ball's code reads in the tick after the push, and the frames show the ball going that way
        // and no other. Unity adds a PurrRigidbody with the class, and not its own Rigidbody: the post-processor marks
        // it [RequireComponent(typeof(PurrRigidbody))], from what its code names
        [UnityTest]
        public IEnumerator TheGamesCodePushesABallThroughItsPurrRigidbody()
        {
            var code = puck.GetComponent<Puck>();
            var required = typeof(Puck).GetCustomAttributes(typeof(RequireComponent), true).Cast<RequireComponent>().Select(r => r.m_Type0).ToList();
            CollectionAssert.Contains(required, typeof(PurrRigidbody), "the post-processor marks Puck [RequireComponent(typeof(PurrRigidbody))]");
            CollectionAssert.DoesNotContain(required, typeof(Rigidbody), "...and asks for no Rigidbody of Unity's");
            Assert.IsNull(puck.GetComponent<Rigidbody>());
            var from = puck.transform.position;
            Assert.AreEqual(0f, code.velocity.magnitude, 1e-6f, "the ball floats where it is: its PurrRigidbody uses no gravity");
            Assert.AreEqual(50f, puck.GetComponent<PurrRigidbody>().maxAngularVelocity, "it may spin as fast as the project says");
            Assert.IsTrue(runner.SendCommand("Yard.Puck_Kick", IdOf(puck), new object[] { new Vector3(4, 0, 0) }));
            yield return Until(() => code.kicks == 1, 10, "the ball's code to give the push");
            // A frame shows a float field blended between two ticks, as it does a place: from two ticks after the one
            // that pushed, both ticks of the blend hold the velocity the push gave
            var pushed = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= pushed + 2, 10, "two ticks after the push");
            Assert.AreEqual(2f, code.velocity.x, 1e-4f, "4 at once over 2 kilograms");
            Assert.AreEqual(0f, code.velocity.y, 1e-4f, "no gravity");
            Assert.AreEqual(0f, code.velocity.z, 1e-4f);
            Assert.AreEqual(2f, puck.GetComponent<PurrRigidbody>().linearVelocity.x, 1e-4f, "plain C# reads the same of the component");
            Assert.AreEqual(2f, puck.GetComponent<PurrRigidbody>().mass, 1e-6f);
            Assert.AreEqual(12f, puck.GetComponent<PurrRigidbody>().maxAngularVelocity, "...and the limit its code gave it");
            yield return Until(() => puck.transform.position.x > from.x + 1, 10, "the ball to go a meter along x");
            Assert.AreEqual(from.y, puck.transform.position.y, 1e-3f, "the ball goes along x alone");
            Assert.AreEqual(from.z, puck.transform.position.z, 1e-3f);
        }

        // The game's own code pulls another object's ball through a PurrRigidbody the Inspector gave it (Leash.target,
        // the Towed ball's): a reference to the ball's entity, which purr baked from the scene. It reads the ball's 2
        // kilograms through it each tick, and a pull of 3 at once along -x is a meter and a half a second, which the
        // frames show the ball going. The Leash has no body of its own, and Unity is asked to add none
        [UnityTest]
        public IEnumerator TheGamesCodePullsAnotherObjectsBallThroughThePurrRigidbodyTheInspectorGaveIt()
        {
            var code = leash.GetComponent<Leash>();
            var required = typeof(Leash).GetCustomAttributes(typeof(RequireComponent), true).Cast<RequireComponent>().Select(r => r.m_Type0).ToList();
            CollectionAssert.DoesNotContain(required, typeof(PurrRigidbody), "another object's PurrRigidbody asks for none on the Leash");
            Assert.IsNull(leash.GetComponent<PurrRigidbody>());
            yield return Until(() => code.weight != 0, 10, "the leash's code to read the ball through its reference");
            var read = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= read + 2, 10, "two ticks after the first read");
            Assert.AreEqual(2f, code.weight, 1e-6f, "the Towed ball's mass, read through Leash.target");
            Assert.AreEqual(0f, code.velocity.magnitude, 1e-6f, "the ball floats where it is: its PurrRigidbody uses no gravity");
            var from = towed.transform.position;
            Assert.IsTrue(runner.SendCommand("Yard.Leash_Tug", IdOf(leash), new object[] { new Vector3(-3, 0, 0) }));
            yield return Until(() => code.tugs == 1, 10, "the leash's code to give the pull");
            var pulled = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= pulled + 2, 10, "two ticks after the pull");
            Assert.AreEqual(-1.5f, code.velocity.x, 1e-4f, "3 at once over 2 kilograms, read through the reference");
            Assert.AreEqual(0f, code.velocity.y, 1e-4f, "no gravity");
            Assert.AreEqual(0f, code.velocity.z, 1e-4f);
            yield return Until(() => towed.transform.position.x < from.x - 1, 10, "the ball to go a meter along -x");
            Assert.AreEqual(from.y, towed.transform.position.y, 1e-3f, "the ball goes along x alone");
            Assert.AreEqual(from.z, towed.transform.position.z, 1e-3f);
            Assert.AreEqual(-6f, leash.transform.position.x, 1e-6f, "the leash stays where it is");
        }

        // No object of the scene has a joint of Unity's, which would need Unity's Rigidbody: the Swing has a
        // PurrHingeJoint, which brought the PurrRigidbody it requires. Its ball, 1.5 meters right of its pivot and 1.5
        // down, swings through the bottom up to the left as high as it started, its arm as long throughout, in its plane
        [UnityTest]
        public IEnumerator ABallSwingsOnAPurrHingeJoint()
        {
            Assert.IsEmpty(SceneObjects.All<Joint>(true).Select(j => j.name).ToList(), "no object of the scene has a joint of Unity's");
            Assert.IsNotNull(swing.GetComponent<PurrRigidbody>(), "the joint requires its object's PurrRigidbody, which Unity added with it");
            CollectionAssert.Contains(typeof(PurrHingeJoint).GetCustomAttributes(typeof(RequireComponent), true).Cast<RequireComponent>().Select(r => r.m_Type0).ToList(), typeof(PurrRigidbody));
            var pivot = new Vector3(5, 9, 5);
            var arm = Mathf.Sqrt(1.5f * 1.5f * 2);
            float end = 0, longest = 0;
            var crossed = false;
            var started = Time.realtimeSinceStartup;
            // Until it has swung left of its pivot and back past it
            while (!(crossed && end < -1 && swing.transform.position.x > pivot.x))
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"the swing didn't go there and back in 20 seconds: it's at {swing.transform.position}");
                yield return null;
                var at = swing.transform.position;
                end = Mathf.Min(end, at.x - pivot.x);
                crossed |= at.x < pivot.x;
                longest = Mathf.Max(longest, Mathf.Abs(Vector3.Distance(at, pivot) - arm));
                Assert.AreEqual(5f, at.z, 1e-3f, "it swings about z, in its plane");
            }
            Assert.Less(longest, 0.02f, "the hinge keeps the ball on its arm");
            Assert.AreEqual(-1.5f, end, 0.1f, "it swings as high on the other side, as far left as it started right");
        }

        // Two boxes whose bodies are PurrRigidbodys, the second welded to the first by a PurrFixedJoint whose Connected
        // Body the Inspector gave it, fall onto the floor as one: 1.5 meters apart throughout, and at rest side by side
        [UnityTest]
        public IEnumerator TwoBoxesFallAsOneOnAPurrFixedJoint()
        {
            Assert.AreSame(welded.GetComponent<PurrRigidbody>(), weldedTo.GetComponent<PurrFixedJoint>().connectedBody);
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

        // The game's own code reaches its object's PurrHingeJoint as it does Unity's HingeJoint (Turner:
        // GetComponent<PurrHingeJoint>() is the joint purr baked from the object's): it turns the motor on at its first
        // tick, 180 degrees a second, and reads the hinge's speed each tick after. The wheel turns about z at that
        // pace, where it is
        [UnityTest]
        public IEnumerator TheGamesCodeTurnsAWheelThroughItsPurrHingeJoint()
        {
            var code = wheel.GetComponent<Turner>();
            Assert.IsFalse(wheel.GetComponent<PurrHingeJoint>().useMotor, "the scene's hinge has no motor: plain C# reads what the Inspector has");
            yield return Until(() => code.motored && Mathf.Abs(code.speed) > 170, 20, "the wheel's code to turn the motor on and read the hinge near its pace");
            var spun = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= spun + 10, 10, "ten ticks more");
            Assert.AreEqual(180f, Mathf.Abs(code.speed), 3f, "the motor turns the hinge at 180 degrees a second, as its code reads it");
            Assert.AreEqual(Mathf.PI, Mathf.Abs(wheel.GetComponent<PurrRigidbody>().angularVelocity.z), 0.05f, "...and plain C# reads the wheel's body turning at that pace");
            var turned = wheel.transform.rotation;
            yield return Until(() => Quaternion.Angle(turned, wheel.transform.rotation) > 30, 10, "the frames to show the wheel turned 30 degrees more");
            Assert.Less(Vector3.Distance(new Vector3(-4, 8, -6), wheel.transform.position), 1e-3f, "the wheel turns where it is");
            Assert.AreEqual(0f, Vector3.Angle(Vector3.forward, wheel.transform.forward), 0.1f, "...about z alone");
        }
    }
}
#endif
