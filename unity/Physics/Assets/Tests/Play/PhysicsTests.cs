// The package's PurrRigidbody and Unity's colliders as the simulation's physics, played in Unity.
// The Physics scene's objects have no script of the game's: a
// floor with a BoxCollider, a ball with a SphereCollider and a PurrRigidbody, a crate with a Rigidbody of Unity's own
// that UnityOnlyPhysics keeps Unity's, and a Dropper whose command spawns the Rock prefab, a PurrRigidbody and a
// SphereCollider; a floating ball with a PurrRigidbody and the game's Kicker, whose code pushes it through the body,
// and another the game's Tugger pulls through a PurrRigidbody the Inspector gave it; the game's Looker, whose code asks Unity's Physics, and the game's
// Coin, a trigger whose marked OnTriggerEnter the simulation sends; an L of two BoxColliders on one object, beside the
// same L kept Unity's own; a capsule along X on a ramp; and a ghost ball on a layer of its own, which the floor's
// passes by, and the game's Spotter, whose code reads the layers; and two plain scripts, a Gauge that reads the ball's
// PurrRigidbody each frame and a Clink on the ball whose OnCollisionEnter Unity never sends; and rigs of each of Unity's
// joints, a pendulum, a motor's wheel, a bar on a limited hinge and one on a sprung hinge, a box on a SpringJoint, a
// limb on a CharacterJoint, two boxes welded, a slider and a box welded to the world, each beside a twin that
// UnityOnlyPhysics keeps Unity's own; and the game's Blaster, whose code blows up two crates, beside UnityBlaster, which
// blows up their twins with Unity's own AddExplosionForce; and the game's Magnet, whose code keeps a list of the bodies
// with its tag and pulls them, beside UnityMagnet, and the game's Updraft, a trigger whose code keeps a list of what is
// in it, beside UnityUpdraft; and the game's Separation, the corpus's, whose code asks an overlap into an array its class
// keeps and pushes its unit off a post, beside UnitySeparation; and a floor and a ramp of Unity's own meshes, each a
// MeshCollider, with a ball on each, beside their twins kept Unity's own.
// purr baked each into the Box3D package's components (compiler/cli/unity_physics.inc), the project's settings into
// the match's tick, gravity and Layer Collision Matrix, and added Box3D to the build with no line of purr.packages. Each test starts the scene
// and a runner of its own, and waits on the clock.

using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Debug = UnityEngine.Debug;
using Object = UnityEngine.Object;
using PurrRigidbody = PurrNet.Cheetah.PurrRigidbody;

namespace Yard.Tests
{
    public class PhysicsTests
    {
        const string Scene = "Assets/Scenes/Physics.unity";
        const float TickSeconds = 1f / Runners.TickRate;

        PurrRunner runner;
        GameObject ball, floor, crate, unityL, dropper;
        SimulationMode modeBefore;
        bool syncBefore;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            modeBefore = Physics.simulationMode;
#pragma warning disable CS0618 // Deprecated from 6000.6 on, and still what it was
            syncBefore = Physics.autoSyncTransforms;
#pragma warning restore CS0618
            yield return StartWith(null, true);
        }

        // The scene and a runner of its own, with the mirror as `mirror` says (null: the runner's default, Off). Without
        // `unityOnly` every object UnityOnlyPhysics keeps Unity's (the crate, the L, the joints' twins) is off from the
        // start, and the test stops Unity's own step for its length (a step syncs every moved collider by itself, and the
        // runner leaves Unity's physics stepping as the project has it): what a query finds is then the mirror's doing
        // alone
        IEnumerator StartWith(PhysicsMirror? mirror, bool unityOnly)
        {
            if (runner != null)
            {
                Object.Destroy(runner.gameObject);
                yield return null;
            }
            yield return SceneManager.LoadSceneAsync(Scene, LoadSceneMode.Single);
            ball = GameObject.Find("Ball");
            floor = GameObject.Find("Floor");
            crate = GameObject.Find("Crate");
            unityL = GameObject.Find("UnityL");
            dropper = GameObject.Find("Dropper");
            Assert.IsNotNull(ball, "the Physics scene has a Ball (Assets/Editor/Setup.cs)");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            if (!unityOnly)
            {
                foreach (var own in SceneObjects.All<UnityOnlyPhysics>()) own.gameObject.SetActive(false);
            }
            Physics.simulationMode = unityOnly ? modeBefore : SimulationMode.Script;
            // As Play does (MatchTests): a runner for the scene, its mirror as the test says, before its first frame
            // shows anything
            var made = Runners.Make();
            if (mirror != null) made.physicsMirror = mirror.Value;
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(ball) && Shown(floor) && Shown(dropper), 30, "the match to show the ball, the floor and the dropper");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            Physics.simulationMode = modeBefore;
            yield return null;
        }

        static bool Shown(GameObject item) => item.TryGetComponent<PurrEntity>(out var view) && view.showing;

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

        static PurrEntityId IdOf(GameObject item) => item.GetComponent<PurrEntity>().entity.id;


        // The x of m x = v, three equations, by Gaussian elimination with the largest pivot
        static double[] Solve(double[,] m, double[] v)
        {
            var a = new double[3, 4];
            for (var i = 0; i < 3; i++)
            {
                for (var j = 0; j < 3; j++) a[i, j] = m[i, j];
                a[i, 3] = v[i];
            }
            for (var c = 0; c < 3; c++)
            {
                var pivot = c;
                for (var r = c + 1; r < 3; r++)
                {
                    if (Math.Abs(a[r, c]) > Math.Abs(a[pivot, c])) pivot = r;
                }
                for (var j = 0; j < 4; j++) (a[c, j], a[pivot, j]) = (a[pivot, j], a[c, j]);
                Assert.AreNotEqual(0.0, a[c, c], "the samples fix the fit");
                for (var r = 0; r < 3; r++)
                {
                    if (r == c) continue;
                    var f = a[r, c] / a[c, c];
                    for (var j = c; j < 4; j++) a[r, j] -= f * a[c, j];
                }
            }
            return new[] { a[0, 3] / a[0, 0], a[1, 3] / a[1, 1], a[2, 3] / a[2, 2] };
        }

        // The ball falls by the project's gravity (ProjectSettings/DynamicsManager.asset, -12, which purr wrote as the
        // match's: Unity's default is -9.81 and the Box3D package's own -10) at the runner's tick (Runners.cs,
        // 0.025 seconds), and comes to rest on the floor with its center half a meter above it.
        //
        // How g is read from what the frames show. At whole ticks n the height is y(n) = A + B n + C n^2, C = -g dt^2 / 2,
        // exactly, for any integrator that steps a constant acceleration (Box3D's substeps among them). A frame shows the
        // ticks blended (the runtime's tick interpolation): (1 - a) y(n - 1) + a y(n), for the packet's Tick n and Alpha
        // a, which is A + B s + C (s^2 + a (1 - a)) at s = n - 1 + a. So every frame of the fall is a sample of a line in
        // (1, s, s^2 + a (1 - a)), and the least squares of all of them give C: a tick of another length than the one
        // assumed here, or another gravity, gives another g.
        [UnityTest]
        public IEnumerator TheBallFallsByTheProjectsGravityAndRestsOnTheFloor()
        {
            Assert.IsNotNull(ball.GetComponent<PurrRigidbody>());
            Assert.IsNull(ball.GetComponent<Rigidbody>(), "the simulation moves the ball: Unity's own physics has no body for it");
            Assert.AreEqual(modeBefore, Physics.simulationMode, "Unity's own physics steps as the project has it while the game runs");
            // Sums of the normal equations of the fit: m[i, j] = sum of x_i x_j, v[i] = sum of x_i y
            var m = new double[3, 3];
            var v = new double[3];
            var samples = 0;
            var ticks = new HashSet<uint>();
            var started = Time.realtimeSinceStartup;
            while (ball.transform.position.y > 2)
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"the ball didn't fall below 2 m in 20 seconds; it's at {ball.transform.position}");
                yield return null;
                double y = ball.transform.position.y;
                if (y >= 9.9 || y <= 2) continue;
                double a = runner.packet.Alpha;
                var s = runner.packet.Tick - 1 + a;
                var x = new[] { 1, s, s * s + a * (1 - a) };
                for (var i = 0; i < 3; i++)
                {
                    for (var j = 0; j < 3; j++) m[i, j] += x[i] * x[j];
                    v[i] += x[i] * y;
                }
                samples++;
                ticks.Add(runner.packet.Tick);
            }
            Assert.GreaterOrEqual(ticks.Count, 6, "the ball was seen at six ticks of its fall at least");
            var gravity = -2 * Solve(m, v)[2] / (TickSeconds * TickSeconds);
            Debug.Log($"[measured] the ball's fall, Unity {Application.unityVersion}: gravity {gravity:F4} from {samples} frames over {ticks.Count} ticks");
            Assert.AreEqual(12, gravity, 0.01, "the match falls by the project's gravity, at the project's tick");

            yield return Resting(ball, 20, "the ball");
            Assert.AreEqual(0.5f, ball.transform.position.y, 0.01f, "a ball a meter across rests with its center half a meter above the floor");
            Assert.AreEqual(0f, ball.transform.position.x, 1e-3f);
            Assert.AreEqual(0f, ball.transform.position.z, 1e-3f);
            // The floor never moves: it has no Transform in the match, and stays where Unity has it
            Assert.AreEqual(new Vector3(0, -0.5f, 0), floor.transform.position);
        }

        // A plain script's Physics.Raycast hits the ball where the simulation has it, falling and at rest: the mirror,
        // WhenAsked, keeps its collider there, with nothing else that would sync it (no step of Unity's)
        [UnityTest]
        public IEnumerator APlainRaycastHitsTheBallWhereTheSimulationHasIt()
        {
            yield return StartWith(PhysicsMirror.WhenAsked, false);
            Assert.AreEqual(SimulationMode.Script, Physics.simulationMode, "nothing steps Unity's physics: the test stopped it");
            var collider = ball.GetComponent<SphereCollider>();
            yield return Until(() => ball.transform.position.y < 8, 20, "the ball to fall below 8 m");
            for (var i = 0; i < 2; i++)
            {
                Assert.IsTrue(Physics.Raycast(new Vector3(0, 50, 0), Vector3.down, out var hit, 100), "the ray down hits something");
                Assert.AreSame(collider, hit.collider, "the ray down hits the ball first");
                Assert.AreEqual(ball.transform.position.y + 0.5f, hit.point.y, 1e-3f, "the ray hits the ball's top, where the frame shows it");
                if (i == 0) yield return Resting(ball, 20, "the ball");
            }
            // Beside the ball the ray goes on to the floor, which the simulation has as scenery
            Assert.IsTrue(Physics.Raycast(new Vector3(3, 50, 3), Vector3.down, out var beside, 100));
            Assert.AreSame(floor.GetComponent<BoxCollider>(), beside.collider);
            Assert.AreEqual(0f, beside.point.y, 1e-4f);
        }

        // What UnityOnlyPhysics marks is Unity's own: no entity, its Rigidbody as it was, and Unity's physics, stepping
        // as the project has it, drops it onto the floor's collider, which is scenery and on whatever the mirror is
        [UnityTest]
        public IEnumerator UnityOnlyPhysicsIsUnitysOwn()
        {
            Assert.IsNull(crate.GetComponent<PurrEntity>(), "the crate is no entity");
            Assert.IsFalse(crate.GetComponent<Rigidbody>().isKinematic, "the crate's Rigidbody is Unity's to move");
            Assert.AreEqual(PhysicsMirror.Off, runner.physicsMirror);
            yield return Resting(crate, 20, "the crate");
            Assert.AreEqual(0.5f, crate.transform.position.y, 0.02f, "a crate a meter high rests with its center half a meter above the floor");
        }

        // A prefab with a PurrRigidbody, spawned by the match: no body of Unity's as it shows its entity, falling by the
        // match, and resting on the floor at its radius
        [UnityTest]
        public IEnumerator ADroppedRockFallsAndRests()
        {
            Assert.IsTrue(runner.SendCommand("Yard.Dropper_Drop", IdOf(dropper), new object[] { new Vector3(2, 3, 2), 1 }));
            GameObject rock = null;
            yield return Until(() => (rock = Rocks().Find(r => Shown(r))) != null, 10, "a rock");
            Assert.IsNull(rock.GetComponent<Rigidbody>());
            yield return Resting(rock, 20, "the rock");
            Assert.AreEqual(0.25f, rock.transform.position.y, 0.01f, "a rock half a meter across rests with its center a quarter of a meter above the floor");
            Assert.AreEqual(2f, rock.transform.position.x, 1e-3f);
        }

        // The game's own code pushes a ball through its PurrRigidbody (Kicker: GetComponent<PurrRigidbody>() is the body
        // purr baked from the object's): 4 at once (ForceMode.Impulse) on a ball of 2 kilograms whose body uses
        // no gravity is 2 meters a second along x, which the ball's code reads in the tick after the push, and the
        // frames show the ball going that way and no other. Unity adds a PurrRigidbody with the class: the
        // post-processor marks it [RequireComponent(typeof(PurrRigidbody))], from what its code reads
        [UnityTest]
        public IEnumerator TheGamesCodePushesABallThroughItsRigidbody()
        {
            var kicked = GameObject.Find("Kicked");
            Assert.IsNotNull(kicked, "the Physics scene has a Kicked ball (Assets/Editor/Setup.cs)");
            var kicker = kicked.GetComponent<Kicker>();
            var required = typeof(Kicker).GetCustomAttributes(typeof(RequireComponent), true).Cast<RequireComponent>().Select(r => r.m_Type0).ToList();
            CollectionAssert.Contains(required, typeof(PurrRigidbody), "the post-processor marks Kicker [RequireComponent(typeof(PurrRigidbody))]");
            CollectionAssert.DoesNotContain(required, typeof(Rigidbody), "...and asks for no Rigidbody of Unity's");
            yield return Until(() => Shown(kicked), 30, "the match to show the kicked ball");
            Assert.IsNull(kicked.GetComponent<Rigidbody>(), "the simulation moves the ball: Unity's own physics never does");
            var from = kicked.transform.position;
            Assert.AreEqual(0f, kicker.velocity.magnitude, 1e-6f, "the ball floats where it is: its Rigidbody uses no gravity");
            Assert.IsTrue(runner.SendCommand("Yard.Kicker_Kick", IdOf(kicked), new object[] { new Vector3(4, 0, 0) }));
            yield return Until(() => kicker.kicks == 1, 10, "the ball's code to give the push");
            // A frame shows a float field blended between two ticks, as it does a place: from two ticks after the one
            // that pushed, both ticks of the blend hold the velocity the push gave
            var pushed = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= pushed + 2, 10, "two ticks after the push");
            Assert.AreEqual(2f, kicker.velocity.x, 1e-4f, "4 at once over 2 kilograms");
            Assert.AreEqual(0f, kicker.velocity.y, 1e-4f, "no gravity");
            Assert.AreEqual(0f, kicker.velocity.z, 1e-4f);
            yield return Until(() => kicked.transform.position.x > from.x + 1, 10, "the ball to go a meter along x");
            Assert.AreEqual(from.y, kicked.transform.position.y, 1e-3f, "the ball goes along x alone");
            Assert.AreEqual(from.z, kicked.transform.position.z, 1e-3f);
        }

        // The game's own code pulls another object's ball through a Rigidbody the Inspector gave it (Tugger.target, the
        // Tugged ball's): a reference to the ball's entity, which purr baked from the scene. It reads the ball's 2
        // kilograms through it each tick, and a pull of 3 at once along -x is a meter and a half a second, which the
        // frames show the ball going. Tugger has no Rigidbody of its own, and Unity is asked to add none
        [UnityTest]
        public IEnumerator TheGamesCodePullsAnotherObjectsBallThroughTheRigidbodyTheInspectorGaveIt()
        {
            var tugged = GameObject.Find("Tugged");
            var tugging = GameObject.Find("Tugger");
            Assert.IsNotNull(tugged, "the Physics scene has a Tugged ball (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(tugging, "the Physics scene has a Tugger");
            var tugger = tugging.GetComponent<Tugger>();
            var required = typeof(Tugger).GetCustomAttributes(typeof(RequireComponent), true).Cast<RequireComponent>().Select(r => r.m_Type0).ToList();
            CollectionAssert.DoesNotContain(required, typeof(PurrRigidbody), "another object's PurrRigidbody asks for none on the Tugger");
            Assert.IsNull(tugging.GetComponent<PurrRigidbody>());
            yield return Until(() => Shown(tugging) && Shown(tugged), 30, "the match to show the tugger and the ball");
            yield return Until(() => tugger.weight != 0, 10, "the tugger's code to read the ball through its reference");
            // A frame shows a float field blended between two ticks: from two ticks after the first that read it, both
            // ticks of the blend hold the mass
            var read = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= read + 2, 10, "two ticks after the first read");
            Assert.AreEqual(2f, tugger.weight, 1e-6f, "the Tugged ball's mass, read through Tugger.target");
            Assert.AreEqual(0f, tugger.velocity.magnitude, 1e-6f, "the ball floats where it is: its Rigidbody uses no gravity");
            var from = tugged.transform.position;
            Assert.IsTrue(runner.SendCommand("Yard.Tugger_Tug", IdOf(tugging), new object[] { new Vector3(-3, 0, 0) }));
            yield return Until(() => tugger.tugs == 1, 10, "the tugger's code to give the pull");
            var pulled = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= pulled + 2, 10, "two ticks after the pull");
            Assert.AreEqual(-1.5f, tugger.velocity.x, 1e-4f, "3 at once over 2 kilograms, read through the reference");
            Assert.AreEqual(0f, tugger.velocity.y, 1e-4f, "no gravity");
            Assert.AreEqual(0f, tugger.velocity.z, 1e-4f);
            yield return Until(() => tugged.transform.position.x < from.x - 1, 10, "the ball to go a meter along -x");
            Assert.AreEqual(from.y, tugged.transform.position.y, 1e-3f, "the ball goes along x alone");
            Assert.AreEqual(from.z, tugged.transform.position.z, 1e-3f);
            Assert.AreEqual(-6f, tugging.transform.position.x, 1e-6f, "the tugger stays where it is");
        }

        // The game's own code asks Unity's Physics in a [Simulate] method (Looker), and the simulation's physics
        // answers: a ray down from 15 meters meets the falling ball, then its top as it rests, hit.transform and
        // hit.collider the ball; an overlap at the floor's middle finds the floor and, once it rests there, the ball
        [UnityTest]
        public IEnumerator TheGamesCodeAsksThePhysicsWhereTheBallIs()
        {
            var looking = GameObject.Find("Looker");
            Assert.IsNotNull(looking, "the Physics scene has a Looker (Assets/Editor/Setup.cs)");
            var looker = looking.GetComponent<Looker>();
            yield return Until(() => Shown(looking), 30, "the match to show the looker");
            yield return Until(() => looker.sees && ball.transform.position.y < 8, 20, "the looker's ray to meet the ball below 8 m");
            // A query sees the last step's world, and a frame blends two ticks: falling, the two can be a tick apart
            Assert.AreEqual(15f - (ball.transform.position.y + 0.5f), looker.below, 0.5f, "the ray meets the falling ball's top");
            Assert.AreEqual(1, looker.near, "the floor alone, while the ball is high");
            yield return Resting(ball, 20, "the ball");
            // From two ticks after the ball came to rest, both ticks of a frame's blend hold what the ray met at rest
            var rested = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= rested + 2, 10, "two ticks after the ball rests");
            Assert.IsTrue(looker.sees);
            Assert.AreEqual(14f, looker.below, 0.01f, "from 15 meters to the top of a ball a meter across resting on the floor");
            Assert.AreEqual(ball.transform.position.y + 0.5f, 15f - looker.below, 1e-3f, "the ray meets the ball's top where the frame shows it");
            Assert.AreEqual(ball.transform.position.y, looker.seen.y, 1e-3f, "hit.transform is the ball");
            Assert.AreEqual(0f, looker.seen.x, 1e-3f);
            Assert.AreEqual(looker.seen.y, looker.seenCollider.y, 1e-4f, "hit.collider is the ball's own");
            Assert.AreEqual(2, looker.near, "the floor and the ball within 2 meters of the floor's middle");
        }

        // The game's own trigger (Coin): its marked OnTriggerEnter is the simulation's, sent once as the falling ball
        // comes into it and handed the ball's collider, and its OnTriggerExit once as the ball leaves. Unity finds no
        // method of either name to call: the post-processor renamed them
        [UnityTest]
        public IEnumerator TheSimulationSendsTheCoinItsTrigger()
        {
            var coined = GameObject.Find("Coin");
            Assert.IsNotNull(coined, "the Physics scene has a Coin (Assets/Editor/Setup.cs)");
            var coin = coined.GetComponent<Coin>();
            const System.Reflection.BindingFlags any = System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.Static
                | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic;
            Assert.IsNull(typeof(Coin).GetMethod("OnTriggerEnter", any), "Unity finds no OnTriggerEnter on the coin to call");
            Assert.IsNull(typeof(Coin).GetMethod("OnTriggerExit", any), "...nor OnTriggerExit");
            yield return Until(() => Shown(coined), 30, "the match to show the coin");
            yield return Resting(ball, 20, "the ball");
            var rested = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= rested + 2, 10, "two ticks after the ball rests");
            Assert.AreEqual(1, coin.picked, "the ball came into the coin once");
            Assert.AreEqual(1, coin.left, "...and left it once");
            Assert.AreEqual(0f, coin.pickedAt.x, 1e-3f, "handed the ball's collider: where the ball was");
            Assert.AreEqual(5f, coin.pickedAt.y, 1f, "...as it came into the coin, 5 meters up");
        }

        // Unity's own physics, on the crate UnityOnlyPhysics keeps Unity's (Landing, plain C#): what PhysX hands its
        // OnCollisionEnter as the crate lands on the floor is what the simulation hands a marked one. The floor comes
        // at the crate (relativeVelocity is up: the other's velocity less this one's, the crate's 6 meters a second
        // after its 1.5 meter fall by the project's gravity of 12), and a contact's normal points from the floor to the
        // crate
        [UnityTest]
        public IEnumerator UnitysOwnCollisionIsWhatTheSimulationHands()
        {
            var landing = crate.GetComponent<Landing>();
            Assert.IsNotNull(landing, "the crate has a Landing (Assets/Editor/Setup.cs)");
            yield return Resting(crate, 20, "the crate");
            Debug.Log($"[physics] Unity's crate landed: relativeVelocity {landing.relativeVelocity:F4}, normal {landing.normal:F4}, {landing.contacts} contacts");
            Assert.GreaterOrEqual(landing.landings, 1, "Unity sent the crate OnCollisionEnter");
            Assert.Greater(landing.relativeVelocity.y, 3f, "the floor comes up at the crate");
            Assert.AreEqual(0f, landing.relativeVelocity.x, 0.1f);
            Assert.AreEqual(0f, landing.relativeVelocity.z, 0.1f);
            Assert.AreEqual(1f, landing.normal.y, 1e-3f, "the normal points from the floor to the crate");
        }

        // An L of two boxes on one object (one Rigidbody, two BoxColliders: the bake makes the second one more part of
        // the body), dropped turned 80 degrees about z, lands on its leg's end and lies down on its leg, its foot up and
        // off the floor: turned 90 degrees, its leg's side a quarter of a meter below its origin on the floor. Unity's
        // own physics lays the same L, which UnityOnlyPhysics keeps Unity's, the same way beside it. With the foot
        // alone (the leg not simulated) it stands on the foot's end, its origin a quarter of a meter below the floor
        [UnityTest]
        public IEnumerator AnLOfTwoBoxesLiesAsUnitysOwnDoes()
        {
            var l = GameObject.Find("L");
            Assert.IsNotNull(l, "the Physics scene has an L (Assets/Editor/Setup.cs)");
            Assert.AreEqual(2, l.GetComponents<BoxCollider>().Length, "the L is two BoxColliders on one object");
            yield return Until(() => Shown(l), 30, "the match to show the L");
            Assert.IsNull(l.GetComponent<Rigidbody>(), "the simulation moves the L");
            Assert.IsFalse(unityL.GetComponent<Rigidbody>().isKinematic, "Unity's own physics moves the other");
            yield return Resting(l, 20, "the L");
            yield return Resting(unityL, 20, "Unity's L");
            foreach (var (item, who) in new[] { (l, "the simulation's L"), (unityL, "Unity's L") })
            {
                var turned = item.transform.rotation.eulerAngles;
                Debug.Log($"[measured] {who} rests at {item.transform.position.ToString("F4")}, turned {turned.ToString("F3")}");
                Assert.Less(Vector3.Angle(Vector3.up, item.transform.right), 3f, $"{who}'s foot points up");
                Assert.Greater(Vector3.Dot(item.transform.up, Vector3.left), 0.999f, $"{who} lies on its leg, along -x");
                Assert.AreEqual(0.25f, item.transform.position.y, 0.02f, $"{who}'s leg is half a meter thick, its origin in its middle");
            }
            Assert.Less(Vector3.Angle(Vector3.up, l.transform.right), 1f, "the simulation's L's foot points straight up");
            Assert.AreEqual(unityL.transform.position.y, l.transform.position.y, 0.02f, "the two lie as high");
            Assert.Less(Quaternion.Angle(unityL.transform.rotation, l.transform.rotation), 2f, "the two lie the same way");
        }

        // A capsule along X (its CapsuleCollider's Direction X-Axis, which the bake turns the package's capsule onto)
        // on a ramp rising 15 degrees toward +z rolls down it toward -z: its axis stays along x, it keeps to its x, and it
        // turns about x by the way it goes over its radius, as a capsule that rolls and doesn't slide does. One along y
        // would stand on its end and tip; one not simulated wouldn't be shown
        [UnityTest]
        public IEnumerator ACapsuleAlongXRollsDownTheRamp()
        {
            var roller = GameObject.Find("Roller");
            Assert.IsNotNull(roller, "the Physics scene has a Roller (Assets/Editor/Setup.cs)");
            yield return Until(() => Shown(roller), 30, "the match to show the roller");
            var from = roller.transform.position;
            // Once on the ramp (it starts a little above it), where it landed, and how far it turned since, counted a
            // turn of over 10 degrees at a time: a frame turns it less than Quaternion.Angle tells from none
            Vector3? landed = null;
            var counted = roller.transform.rotation;
            var turned = 0f;
            var started = Time.realtimeSinceStartup;
            while (roller.transform.position.z > from.z - 2)
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"the roller didn't roll 2 meters in 20 seconds; it's at {roller.transform.position}");
                yield return null;
                var at = roller.transform.position;
                if (landed == null)
                {
                    if (from.y - at.y > 0.15f)
                    {
                        landed = at;
                        counted = roller.transform.rotation;
                    }
                }
                else if (Quaternion.Angle(counted, roller.transform.rotation) > 10)
                {
                    turned += Quaternion.Angle(counted, roller.transform.rotation) * Mathf.Deg2Rad;
                    counted = roller.transform.rotation;
                }
                Assert.Greater(Mathf.Abs(Vector3.Dot(roller.transform.right, Vector3.right)), 0.999f, "the capsule's axis stays along x");
                Assert.AreEqual(from.x, at.x, 0.01f, "it rolls straight down, along z");
            }
            turned += Quaternion.Angle(counted, roller.transform.rotation) * Mathf.Deg2Rad;
            var gone = Vector3.Distance(landed.Value, roller.transform.position);
            Debug.Log($"[measured] the roller went {gone:F3} m turning {turned:F3} radians, {turned * 0.25f / gone:F4} of rolling");
            Assert.Greater(gone, 1.5f);
            Assert.AreEqual(gone / 0.25f, turned, 0.1f * gone / 0.25f, "it turns by the way it goes over its radius, a quarter of a meter");
        }

        // Meshes the editor exported: a ball dropped onto a MeshCollider of Unity's Plane rests
        // on it, its center half a meter up, and one dropped onto a ramp, a MeshCollider of Unity's Cube rising 15
        // degrees, rolls down it, each as its twin that UnityOnlyPhysics keeps Unity's own does beside it. A rolling ball
        // goes at 5/7 g sin 15 degrees, 1.8 m/s², in either physics: the two take as long over the same 2 meters of
        // their ramps (Rollers). With no mesh in the simulation the balls fall through
        [UnityTest]
        public IEnumerator BallsOnMeshesRestAndRollAsUnitysOwnDo()
        {
            var meshFloor = GameObject.Find("MeshFloor");
            Assert.IsNotNull(meshFloor, "the Physics scene has a MeshFloor (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(meshFloor.GetComponent<MeshCollider>().sharedMesh, "the floor's MeshCollider has Unity's Plane");
            var rollers = new[] { GameObject.Find("MeshRoller"), GameObject.Find("MeshRollerUnity") };
            var balls = new[] { GameObject.Find("MeshBall"), GameObject.Find("MeshBallUnity") };
            yield return Until(() => Shown(rollers[0]) && Shown(balls[0]), 30, "the match to show the balls on the meshes");
            Assert.IsNull(rollers[0].GetComponent<Rigidbody>(), "the simulation moves the roller");
            Assert.IsFalse(rollers[1].GetComponent<Rigidbody>().isKinematic, "Unity's own physics moves the other");
            var ramps = new[] { GameObject.Find("MeshRamp"), GameObject.Find("MeshRampUnity") };
            yield return Rollers.RollAlike(runner, rollers, ramps, new Vector3(0, 1.4f, 2), Vector3.back, -1.5f, 0.5f, 9.5f, "the ramp's mesh");
            foreach (var ball in balls) yield return Resting(ball, 20, ball.name);
            foreach (var ball in balls)
            {
                Debug.Log($"[measured] {ball.name} rests at {ball.transform.position.ToString("F4")}");
                Assert.AreEqual(10.5f, ball.transform.position.y, 0.02f, $"{ball.name} rests on the Plane's mesh, half a meter over it");
            }
            Assert.AreEqual(balls[1].transform.position.y, balls[0].transform.position.y, 0.01f, "the two rest as high");
        }

        // A Convex MeshCollider of Unity's Cube on a Rigidbody (MeshCrate, beside the mesh floor's ramp), 1 by 0.5 by 2
        // meters and turned 45 degrees about y, dropped 3 meters onto the floor: a hull of the cube's corners on its
        // body, which comes to rest a quarter meter up and still turned, as its twin that UnityOnlyPhysics keeps Unity's
        // own does beside it. With no hull in the simulation the crate falls through
        [UnityTest]
        public IEnumerator AConvexCrateFallsAndRestsAsUnitysOwnDoes()
        {
            var crates = new[] { GameObject.Find("MeshCrate"), GameObject.Find("MeshCrateUnity") };
            Assert.IsNotNull(crates[0], "the Physics scene has a MeshCrate (Assets/Editor/Setup.cs)");
            Assert.IsTrue(crates[0].GetComponent<MeshCollider>().convex, "the crate's MeshCollider is Convex");
            yield return Until(() => Shown(crates[0]), 30, "the match to show the crate");
            Assert.IsNull(crates[0].GetComponent<Rigidbody>(), "the simulation moves the crate");
            Assert.IsFalse(crates[1].GetComponent<Rigidbody>().isKinematic, "Unity's own physics moves the other");
            foreach (var crate in crates) yield return Resting(crate, 20, crate.name);
            foreach (var crate in crates)
            {
                Debug.Log($"[measured] {crate.name} rests at {crate.transform.position.ToString("F4")}, turned {crate.transform.eulerAngles.ToString("F2")}");
                Assert.AreEqual(10.25f, crate.transform.position.y, 0.02f, $"{crate.name} rests on the Plane's mesh, a quarter meter over it");
                Assert.Less(Quaternion.Angle(crate.transform.rotation, Quaternion.Euler(0, 45, 0)), 2f, $"{crate.name} lies as it fell, turned 45 degrees");
            }
            Assert.AreEqual(crates[1].transform.position.y, crates[0].transform.position.y, 0.01f, "the two rest as high");
        }

        // A terrain the editor exported, a TerrainCollider's height field: a ball rolls
        // down its 14 degree slope, one dropped onto its flat rests there, its center half a meter up, and one dropped
        // over its hole falls through it, each as its twin on a terrain of the same TerrainData that UnityOnlyPhysics
        // keeps Unity's own does beside it. A rolling ball goes at 5/7 g sin 14 degrees, 1.7 m/s², in either physics:
        // the two take as long over the same 4.5 meters of it (Rollers). With no terrain in the simulation all three fall
        [UnityTest]
        public IEnumerator BallsOnATerrainRollRestAndFallThroughItsHoleAsUnitysOwnDo()
        {
            var hill = GameObject.Find("Hill");
            Assert.IsNotNull(hill, "the Physics scene has a Hill (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(hill.GetComponent<TerrainCollider>().terrainData, "the hill's TerrainCollider has its TerrainData");
            var rollers = new[] { GameObject.Find("HillRoller"), GameObject.Find("HillRollerUnity") };
            var balls = new[] { GameObject.Find("HillBall"), GameObject.Find("HillBallUnity") };
            var fallers = new[] { GameObject.Find("HillFaller"), GameObject.Find("HillFallerUnity") };
            yield return Until(() => Shown(rollers[0]) && Shown(balls[0]) && Shown(fallers[0]), 30, "the match to show the balls on the terrain");
            Assert.IsNull(rollers[0].GetComponent<Rigidbody>(), "the simulation moves the roller");
            Assert.IsFalse(rollers[1].GetComponent<Rigidbody>().isKinematic, "Unity's own physics moves the other");
            var hills = new[] { hill, GameObject.Find("HillUnity") };
            yield return Rollers.RollAlike(runner, rollers, hills, new Vector3(2, 4.2f, 16), Vector3.right, 2.5f, 7, 0, "the terrain");
            foreach (var ball in balls) yield return Resting(ball, 20, ball.name);
            foreach (var ball in balls)
            {
                Debug.Log($"[measured] {ball.name} rests at {ball.transform.position.ToString("F4")}");
                Assert.AreEqual(0.5f, ball.transform.position.y, 0.02f, $"{ball.name} rests on the terrain's flat, half a meter over it");
            }
            Assert.AreEqual(balls[1].transform.position.y, balls[0].transform.position.y, 0.01f, "the two rest as high");
            foreach (var faller in fallers)
            {
                Assert.Less(faller.transform.position.y, -2, $"{faller.name} fell through the terrain's hole");
                Assert.AreEqual(86, faller.transform.position.x, 0.01f, $"{faller.name} fell straight, touching nothing");
            }
        }

        // A second collider of a kind on one object (Pair's second BoxCollider, 3 meters along x), which purr makes an
        // entity of its own under the object's: the game's code that meets it with a ray finds its object as Unity's
        // would, hit.collider.GetComponent<Pair>() the object's Pair and hit.collider.gameObject the object
        [UnityTest]
        public IEnumerator ASecondCollidersObjectIsItsObject()
        {
            var paired = GameObject.Find("Pair");
            Assert.IsNotNull(paired, "the Physics scene has a Pair (Assets/Editor/Setup.cs)");
            Assert.AreEqual(2, paired.GetComponents<BoxCollider>().Length, "the Pair is two BoxColliders on one object");
            var pair = paired.GetComponent<Pair>();
            yield return Until(() => Shown(paired), 30, "the match to show the pair");
            var shown = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= shown + 2, 10, "two ticks after the pair is shown");
            Assert.AreEqual(7, pair.found, "the second box's GetComponent<Pair>() is the object's Pair (-2: none, -1: the ray met nothing)");
            Assert.IsTrue(pair.sameObject, "the second box's gameObject is the object");
        }

        // Unity's layers: the project names the layer Ghost, 8, and its Layer Collision
        // Matrix has Ghost and Default pass each other by (Assets/Editor/Setup.cs), which purr bakes into every
        // collider's filter. The ghost ball, on Ghost, falls through the floor, on Default, and rests on the ghost floor,
        // on Ghost, 3 meters below it. The Spotter's code (Spotter) reads the layers as Unity has them: Ghost's number
        // and bit, its own layer, the matrix, and with its LayerMask, Ghost alone as the Inspector set it, a ray that
        // passes the floor by and meets the ghost ball's top
        [UnityTest]
        public IEnumerator AGhostFallsThroughTheFloorOntoItsOwnLayer()
        {
            Assert.AreEqual(8, LayerMask.NameToLayer("Ghost"), "the project names the layer Ghost, 8 (Assets/Editor/Setup.cs)");
            Assert.IsTrue(Physics.GetIgnoreLayerCollision(0, 8), "the project's matrix has Default and Ghost pass each other by");
            var ghost = GameObject.Find("Ghost");
            var spotting = GameObject.Find("Spotter");
            Assert.IsNotNull(ghost, "the Physics scene has a Ghost (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(spotting, "...and a Spotter");
            Assert.AreEqual(8, ghost.layer);
            var spotter = spotting.GetComponent<Spotter>();
            yield return Until(() => Shown(ghost) && Shown(spotting), 30, "the match to show the ghost ball and the spotter");
            yield return Until(() => ghost.transform.position.y < -1, 20, "the ghost ball to fall through the floor");
            yield return Resting(ghost, 20, "the ghost ball");
            Assert.AreEqual(-2.5f, ghost.transform.position.y, 0.01f, "a ball a meter across rests on the ghost floor, whose top is at -3");
            var rested = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= rested + 2, 10, "two ticks after the ghost ball rests");
            Assert.AreEqual(8, spotter.ghostLayer, "LayerMask.NameToLayer(\"Ghost\") in simulated code");
            Assert.AreEqual(1 << 8, spotter.ghostMask, "LayerMask.GetMask(\"Ghost\") in simulated code");
            Assert.AreEqual(1 << 8, spotter.ghosts.value, "the Spotter's LayerMask, Ghost alone as the Inspector set it");
            Assert.AreEqual(8, spotter.mine, "the Spotter's own layer, gameObject.layer in simulated code");
            Assert.IsTrue(spotter.passes, "Physics.GetIgnoreLayerCollision(Default, Ghost) in simulated code");
            Assert.IsTrue(spotter.sees, "the Spotter's ray of Ghost alone meets something");
            Assert.AreEqual(8, spotter.metLayer, "...on Ghost: hit.collider.gameObject.layer");
            Assert.AreEqual(15f - (ghost.transform.position.y + 0.5f), spotter.below, 1e-3f, "...the ghost ball's top, through the floor");
        }

        // A layer set from simulated code (Phaser: `gameObject.layer = LayerMask.NameToLayer("Ghost")` on its fiftieth tick):
        // the object goes to Ghost, as its code then reads, and both its BoxColliders with it, the second of which purr
        // makes an entity of its own, which follows its object's layer. Before, rays of Default meet the boxes and rays
        // of Ghost nothing; after, rays of Default pass them by onto the floor and rays of Ghost meet them
        [UnityTest]
        public IEnumerator ALayerSetFromCodeTakesTheObjectsColliders()
        {
            var phasing = GameObject.Find("Phaser");
            Assert.IsNotNull(phasing, "the Physics scene has a Phaser (Assets/Editor/Setup.cs)");
            Assert.AreEqual(2, phasing.GetComponents<BoxCollider>().Length, "the Phaser is two BoxColliders on one object");
            var phaser = phasing.GetComponent<Phaser>();
            yield return Until(() => Shown(phasing) && phaser.ticks >= 3 && phaser.ticks < 40, 30, "the match to show the phaser, before its set");
            Assert.AreEqual(0, phaser.mine, "on Default before its set");
            Assert.AreEqual(4.5f, phaser.firstOnDefault, 1e-3f, "a ray of Default meets the first box's top before the set");
            Assert.AreEqual(4.5f, phaser.secondOnDefault, 1e-3f, "...and the second's");
            Assert.AreEqual(-1f, phaser.firstOnGhost, "a ray of Ghost meets nothing before the set");
            Assert.AreEqual(-1f, phaser.secondOnGhost, "...over the second box either");
            // Read once the floats stand still: a frame blends them between ticks
            yield return Until(() => phaser.ticks >= 56, 10, "the phaser's 56th tick, six after its set");
            Assert.AreEqual(8, phaser.mine, "on Ghost after its set, as its code reads gameObject.layer");
            Assert.AreEqual(5.5f, phaser.firstOnDefault, 1e-3f, "a ray of Default passes the first box by onto the floor after the set");
            Assert.AreEqual(5.5f, phaser.secondOnDefault, 1e-3f, "...and the second box, which follows its object's layer");
            Assert.AreEqual(4.5f, phaser.firstOnGhost, 1e-3f, "a ray of Ghost meets the first box's top after the set");
            Assert.AreEqual(4.5f, phaser.secondOnGhost, 1e-3f, "...and the second's");
        }

        // A collider turned off and on from simulated code (`GetComponent<Collider>().enabled`): the Trapdoor's goes off on
        // its fiftieth tick, as its code then reads, and the crate resting on it falls through onto the floor; the
        // Hatch's is off in the Inspector, which purr bakes off, and its code turns it on on its tenth tick, before the
        // ball dropped over it gets there, so the ball lands on it
        [UnityTest]
        public IEnumerator AColliderTurnedOffFromCode()
        {
            var trapdoor = GameObject.Find("Trapdoor");
            var crate = GameObject.Find("TrapCrate");
            var hatch = GameObject.Find("Hatch");
            var ball = GameObject.Find("HatchBall");
            Assert.IsNotNull(trapdoor, "the Physics scene has a Trapdoor (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(crate, "...and its crate");
            Assert.IsNotNull(hatch, "...and a Hatch");
            Assert.IsNotNull(ball, "...and its ball");
            Assert.IsFalse(hatch.GetComponent<BoxCollider>().enabled, "the Hatch's box is off in the Inspector");
            var door = trapdoor.GetComponent<Trapdoor>();
            yield return Until(() => Shown(crate) && door.ticks >= 3 && door.ticks < 40, 30, "the match to show the crate, before the trapdoor opens");
            Assert.IsTrue(door.shut, "the trapdoor's collider is on before it opens, as its code reads");
            Assert.AreEqual(2.75f, crate.transform.position.y, 0.05f, "the crate rests on the trapdoor before it opens");
            yield return Until(() => door.ticks >= 110, 10, "the trapdoor's 110th tick, a second and a half after it opens");
            Assert.IsFalse(door.shut, "the trapdoor's collider is off after it opens, as its code reads");
            Assert.AreEqual(0.25f, crate.transform.position.y, 0.05f, "the crate fell through the trapdoor onto the floor");
            Assert.AreEqual(2.75f, ball.transform.position.y, 0.05f, "the ball landed on the hatch its code turned on");
        }

        // A lift (Assets/Game/Lift.cs), kinematic, that its code sends a meter up over forty ticks with
        // Rigidbody.MovePosition and then turns a quarter about y over twenty with MoveRotation: after, it's where it was
        // sent, as its code read it still, and the crate on it went up with it
        [UnityTest]
        public IEnumerator AKinematicBodySentByItsCode()
        {
            var lift = GameObject.Find("Lift");
            var liftCrate = GameObject.Find("LiftCrate");
            Assert.IsNotNull(lift, "the Physics scene has a Lift (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(liftCrate, "...and its crate");
            Assert.IsTrue(lift.GetComponent<PurrRigidbody>().isKinematic, "the Lift's Rigidbody is kinematic");
            var code = lift.GetComponent<Lift>();
            yield return Until(() => Shown(lift) && Shown(liftCrate) && code.ticks >= 3 && code.ticks < 20, 30, "the match to show the lift, before it rises");
            Assert.AreEqual(0.5f, lift.transform.position.y, 1e-4f, "the lift is where the scene has it before it rises");
            Assert.AreEqual(0.85f, liftCrate.transform.position.y, 0.05f, "the crate rests on the lift before it rises");
            yield return Until(() => code.ticks >= 110, 10, "the lift's 110th tick, after it rose and turned");
            Assert.AreEqual(3f, lift.transform.position.x, 1e-3f, "the lift rose straight up");
            Assert.AreEqual(1.5f, lift.transform.position.y, 1e-3f, "the lift is a meter up, where its code sent it");
            Assert.AreEqual(-7f, lift.transform.position.z, 1e-3f, "the lift rose straight up");
            Assert.Less(Quaternion.Angle(lift.transform.rotation, Quaternion.Euler(0, 90, 0)), 0.05f, "the lift is turned a quarter about y, as its code turned it");
            Assert.Less(Vector3.Distance(new Vector3(0, 0.025f, 0), code.rising), 1e-5f, "the lift says how fast it's sent up while it is, as its code reads it");
            Assert.AreEqual(Vector3.zero, code.speed, "the lift is still after it was sent, as its code reads it");
            Assert.AreEqual(1.85f, liftCrate.transform.position.y, 0.05f, "the crate went up with the lift, on it");
        }

        // A blast in simulated code (Assets/Game/Blaster.cs: the four-argument AddExplosionForce, ForceMode.Force, on what
        // an overlap finds) pushes and turns its two crates as Unity's own AddExplosionForce pushes and turns their twins
        // (UnityBlaster), the unturned cube of a kilogram and the turned one of 2: the push is Unity's, given at Unity's
        // point, as far as Unity's falloff lets it. Neither falls nor slows, so each keeps
        // what the blast gave it, and each reads as plain C# reads its Rigidbody, the simulation's the match's (Piece 7)
        [UnityTest]
        public IEnumerator ABlastPushesAsUnitysOwnDoes()
        {
            var code = GameObject.Find("Blaster")?.GetComponent<Blaster>();
            var own = GameObject.Find("BlasterUnity")?.GetComponent<UnityBlaster>();
            Assert.IsNotNull(code, "the Physics scene has a Blaster (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(own, "...and its twin BlasterUnity, with a UnityBlaster");
            var crates = new[] { Twins("BlastCrate1"), Twins("BlastCrate2") };
            yield return Until(() => crates.All(c => Shown(c.simulated)) && code.ticks >= 3 && code.ticks < 40, 30, "the match to show the crates, before the blast");
            foreach (var (crate, _) in crates)
                Assert.AreEqual(Vector3.zero, crate.GetComponent<PurrRigidbody>().linearVelocity, $"{crate.name} is still before the blast");
            yield return Until(() => code.ticks >= 45 && own.blown, 10, "both blasts, and a few ticks after the simulation's");
            // Unity's own steps its twins after the FixedUpdate that blew them
            yield return new WaitForFixedUpdate();
            yield return new WaitForFixedUpdate();
            Assert.AreEqual(2, code.pushed, "the blast found the two crates, and only them");
            foreach (var (crate, twin) in crates)
            {
                var body = crate.GetComponent<PurrRigidbody>();
                var ownBody = twin.GetComponent<Rigidbody>();
                Debug.Log($"[measured] {crate.name}: the simulation's goes {body.linearVelocity.ToString("F5")} turning {body.angularVelocity.ToString("F5")}; " +
                          $"Unity's {ownBody.linearVelocity.ToString("F5")} turning {ownBody.angularVelocity.ToString("F5")}");
                Assert.Greater(ownBody.linearVelocity.magnitude, 1f, $"Unity's own blast pushed {twin.name}");
                Assert.Greater(ownBody.angularVelocity.magnitude, 0.5f, $"...and turned it");
                Assert.Less(Vector3.Distance(body.linearVelocity, ownBody.linearVelocity), 2e-3f, $"{crate.name} is pushed as its twin is");
                Assert.Less(Vector3.Distance(body.angularVelocity, ownBody.angularVelocity), 2e-3f, $"{crate.name} turns as its twin does");
            }
        }

        // The corpus's magnet in simulated code (Assets/Game/Magnet.cs: a List<Rigidbody> filled in Start from
        // FindObjectsOfType<Rigidbody>() with CompareTag, looped each tick with AddForce) keeps its tagged crate alone and
        // pulls it for 15 ticks as Unity's own pulls its twin (UnityMagnet), the pull worked out each tick from where the
        // step before left the crate; the untagged crate beside it isn't touched. Neither falls nor slows, so each keeps
        // what the pull gave it. The first pull is in the first tick, before any step, where the crate is where the scene
        // has it (Box3D's PlaceAtSpawn): a body placed at its first step alone was at the origin then, out of the
        // magnet's reach, and the crate was pulled 14 times to its twin's 15
        [UnityTest]
        public IEnumerator AMagnetKeepsItsBodiesAndPullsAsUnitysOwnDoes()
        {
            var code = GameObject.Find("Magnet")?.GetComponent<Magnet>();
            var own = GameObject.Find("MagnetUnity")?.GetComponent<UnityMagnet>();
            Assert.IsNotNull(code, "the Physics scene has a Magnet (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(own, "...and its twin MagnetUnity, with a UnityMagnet");
            var (crate, twin) = Twins("MagnetCrate");
            var (plain, _) = Twins("MagnetPlain");
            yield return Until(() => Shown(crate) && code.ticks >= 20 && own.steps >= 20, 30, "the match to show the crate, and both magnets to have let go");
            yield return new WaitForFixedUpdate();
            Assert.AreEqual(1, code.kept, "the simulation's magnet kept the one body tagged Metal");
            Assert.AreEqual(1, own.kept, "...and Unity's the one tagged Iron");
            Assert.AreEqual((1, 1), (code.keptAtFirst, own.keptAtFirst), "each had it in its list by its first FixedUpdate, from its Start");
            var body = crate.GetComponent<PurrRigidbody>();
            var ownBody = twin.GetComponent<Rigidbody>();
            Debug.Log($"[measured] MagnetCrate: the simulation's goes {body.linearVelocity.ToString("F5")}; Unity's {ownBody.linearVelocity.ToString("F5")}");
            Assert.Less(ownBody.linearVelocity.x, -1f, "Unity's own magnet pulled its crate toward it");
            Assert.Less(Vector3.Distance(body.linearVelocity, ownBody.linearVelocity), 2e-3f, "the crate is pulled as its twin is");
            Assert.AreEqual(Vector3.zero, plain.GetComponent<PurrRigidbody>().linearVelocity, "the untagged crate isn't pulled");
        }

        // A trigger in simulated code that keeps a List<Rigidbody> of what is in it (Assets/Game/Updraft.cs: filled by
        // OnTriggerEnter, emptied by OnTriggerExit, lifted each tick in FixedUpdate) holds the falling crate from the tick
        // it comes in to the tick it leaves, for as many ticks as Unity's own does its twin (UnityUpdraft): in as the step
        // of the 31st tick ends, out as the 53rd's does, held 22 ticks, the ticks Assets/Editor/Setup.cs worked out.
        // Unity's own says each a step later, in its 32nd and 54th: PhysX finds what is in a trigger from where a step
        // began, so the twin is a step further down (32 steps of falling, 12.6 up) when it is said to have come in
        [UnityTest]
        public IEnumerator ATriggersListHoldsWhatIsInItAsUnitysOwnDoes()
        {
            var code = GameObject.Find("Updraft")?.GetComponent<Updraft>();
            var own = GameObject.Find("UpdraftUnity")?.GetComponent<UnityUpdraft>();
            Assert.IsNotNull(code, "the Physics scene has an Updraft (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(own, "...and its twin UpdraftUnity, with a UnityUpdraft");
            var (crate, _) = Twins("UpdraftCrate");
            yield return Until(() => Shown(crate) && code.leftAt > 0 && own.leftAt > 0, 30, "the crate to fall through both updrafts");
            Debug.Log($"[measured] UpdraftCrate: the simulation's came in on tick {code.enteredAt}, left on {code.leftAt}, held {code.held}; " +
                      $"Unity's {own.enteredAt}, {own.leftAt}, {own.held}, in at {own.enteredY:F4} up");
            Assert.AreEqual((31, 53, 22), (code.enteredAt, code.leftAt, code.held), "the simulation's trigger held its crate as Setup worked out");
            Assert.AreEqual((32, 54, 22), (own.enteredAt, own.leftAt, own.held), "Unity's own held the twin as long, each said a step later");
            Assert.AreEqual(16.56f - 12f * TickSeconds * TickSeconds * (32 * 33 / 2), own.enteredY, 0.01f, "...its twin 32 steps down as PhysX said it came in");
        }

        // The corpus's separation in simulated code (Assets/Game/Separation.cs: Physics.OverlapSphereNonAlloc into
        // `static readonly Collider[] buffer = new Collider[32]`, read to the count the call returns) finds its unit and
        // the post on its second tick, keeps one of them in an array one long, and pushes the unit off the post to its
        // 60th as Unity's own pushes its twin (UnitySeparation): the unit ends where the twin does, 12 meters along z. The
        // unit is a collider with no Rigidbody, which its code moves by its Transform: its static body goes with it
        // (Box3D's StaticAtTransform), where its Transform was once put back at the body each tick and it never moved
        [UnityTest]
        public IEnumerator ASeparationsArrayHoldsWhatItsOverlapFoundAsUnitysOwnDoes()
        {
            var (unit, twin) = Twins("SeparationUnit");
            var code = unit.GetComponent<Separation>();
            var own = twin.GetComponent<UnitySeparation>();
            Assert.IsNotNull(code, "SeparationUnit has a Separation (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(own, "...and SeparationUnitUnity a UnitySeparation");
            yield return Until(() => Shown(unit) && code.ticks >= 70 && own.steps >= 70, 30, "both units to have been pushed off their posts");
            yield return new WaitForFixedUpdate();
            var at = unit.transform.position;
            var ownAt = twin.transform.position - new Vector3(0, 0, 12);
            Debug.Log($"[measured] SeparationUnit: the simulation's found {code.found}, kept {code.keptInOne} in one, ends at {at.ToString("F5")}; " +
                      $"Unity's {own.found}, {own.keptInOne}, {ownAt.ToString("F5")}");
            Assert.AreEqual((2, 1), (own.found, own.keptInOne), "Unity's own overlap found its unit and the post, and kept one in an array one long");
            Assert.AreEqual((own.found, own.keptInOne), (code.found, code.keptInOne), "the simulation's found and kept as Unity's");
            Assert.Less(ownAt.x, -60.1f, "Unity's own separation pushed its unit off the post, along -x");
            Assert.Less(Vector3.Distance(at, ownAt), 1e-4f, "the unit is where its twin is");
        }

        // Joints: each rig of Assets/Editor/Setup.cs beside its twin, which UnityOnlyPhysics
        // keeps Unity's own, the twin 1.5 meters nearer along z. What the simulation's does is what PhysX does with the
        // same joint, where both come to rest or keep a pace: a sign of an angle or a motor the other way round, or a
        // spring of another stiffness, would part them

        // A rig and its twin, as the scene has them
        static (GameObject simulated, GameObject own) Twins(string name)
        {
            var simulated = GameObject.Find(name);
            var own = GameObject.Find(name + "Unity");
            Assert.IsNotNull(simulated, $"the Physics scene has a {name} (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(own, $"...and its twin {name}Unity");
            Assert.IsNull(own.GetComponent<PurrEntity>(), $"{name}Unity is Unity's own");
            return (simulated, own);
        }

        // How far an object has turned about z from where it started (unturned): its x axis's angle from the world's
        static float TurnedAboutZ(GameObject item) => Vector3.SignedAngle(Vector3.right, item.transform.right, Vector3.forward);

        // A pendulum on a hinge to the world, its ball 1.5 meters right of its pivot and 1.5 down, swings through the
        // bottom up to the left as high as it started, its arm as long throughout, as Unity's twin does
        [UnityTest]
        public IEnumerator APendulumSwingsAsUnitysOwnDoes()
        {
            var (pendulum, own) = Twins("Pendulum");
            yield return Until(() => Shown(pendulum), 30, "the match to show the pendulum");
            var arm = Mathf.Sqrt(1.5f * 1.5f * 2);
            var ends = new float[2];
            var crossed = new bool[2];
            var longest = 0f;
            var started = Time.realtimeSinceStartup;
            // Until each has swung left of its pivot and back past it
            while (!(crossed[0] && ends[0] < -1 && pendulum.transform.position.x > -8 && crossed[1] && ends[1] < -1 && own.transform.position.x > -8))
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"the pendulums didn't swing there and back in 20 seconds: the simulation's at {pendulum.transform.position}, Unity's at {own.transform.position}");
                yield return null;
                for (var i = 0; i < 2; i++)
                {
                    var at = (i == 0 ? pendulum : own).transform.position;
                    var pivot = new Vector3(-8, 9, i == 0 ? -9 : -7.5f);
                    ends[i] = Mathf.Min(ends[i], at.x - pivot.x);
                    crossed[i] |= at.x < pivot.x;
                    if (i == 0) longest = Mathf.Max(longest, Mathf.Abs(Vector3.Distance(at, pivot) - arm));
                    if (i == 0) Assert.AreEqual(-9f, at.z, 1e-3f, "it swings about z, in its plane");
                }
            }
            Debug.Log($"[measured] the simulation's pendulum swung to {ends[0]:F4} m of its pivot, its arm off by {longest:F4} at most; Unity's to {ends[1]:F4}");
            Assert.Less(longest, 0.02f, "the hinge keeps the ball on its arm");
            Assert.AreEqual(-1.5f, ends[0], 0.1f, "it swings as high on the other side, as far left as it started right");
            Assert.AreEqual(ends[1], ends[0], 0.1f, "...as Unity's does");
        }

        // A hinge's motor of 180 degrees a second turns a wheel about z at that pace, the same way round as Unity's twin:
        // each as plain C# reads its Rigidbody, the simulation's the match's (Piece 7)
        [UnityTest]
        public IEnumerator AHingesMotorTurnsTheWheelAsUnitysOwnDoes()
        {
            var (wheel, own) = Twins("Wheel");
            yield return Until(() => Shown(wheel), 30, "the match to show the wheel");
            var body = wheel.GetComponent<PurrRigidbody>();
            var ownBody = own.GetComponent<Rigidbody>();
            yield return Until(() => Mathf.Abs(body.angularVelocity.z) > 3 && Mathf.Abs(ownBody.angularVelocity.z) > 3, 20, "both wheels to turn faster than 3 radians a second");
            var spun = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= spun + 10, 10, "ten ticks more");
            Debug.Log($"[measured] the simulation's wheel turns at {body.angularVelocity.ToString("F4")}, Unity's at {ownBody.angularVelocity.ToString("F4")}");
            Assert.AreEqual(Mathf.PI, Mathf.Abs(body.angularVelocity.z), 0.05f, "the motor turns it at 180 degrees a second");
            Assert.AreEqual(ownBody.angularVelocity.z, body.angularVelocity.z, 0.1f, "...the same way round as Unity's");
            Assert.AreEqual(0f, new Vector2(body.angularVelocity.x, body.angularVelocity.y).magnitude, 1e-3f, "...about z alone");
            Assert.Less(Vector3.Distance(new Vector3(-4, 8, -9), wheel.transform.position), 1e-3f, "...where it is");
        }

        // A bar hinged at its left end between -20 and 45 degrees falls to the limit Unity's twin falls to, and rests
        // on it; and the same bar held by the hinge's spring rests where its weight and the spring meet, about 6.8
        // degrees down (100 a radian against 12 newton meters), where Unity's does
        [UnityTest]
        public IEnumerator HingedBarsRestOnTheLimitAndTheSpringAsUnitysOwnDo()
        {
            var (bar, own) = Twins("Bar");
            var (sprung, ownSprung) = Twins("SprungBar");
            yield return Until(() => Shown(bar) && Shown(sprung), 30, "the match to show the bars");
            foreach (var item in new[] { bar, own, sprung, ownSprung }) yield return Resting(item, 20, item.name);
            Debug.Log($"[measured] the limited bar rests at {TurnedAboutZ(bar):F3} degrees, Unity's at {TurnedAboutZ(own):F3}; " +
                      $"the sprung bar at {TurnedAboutZ(sprung):F3}, Unity's at {TurnedAboutZ(ownSprung):F3}");
            Assert.AreEqual(TurnedAboutZ(own), TurnedAboutZ(bar), 2f, "the bar rests on the limit Unity's rests on");
            Assert.AreEqual(-20f, TurnedAboutZ(bar), 2f, "...the lower, 20 degrees down");
            Assert.AreEqual(TurnedAboutZ(ownSprung), TurnedAboutZ(sprung), 1f, "the spring holds the bar where Unity's does");
            Assert.AreEqual(-6.8f, TurnedAboutZ(sprung), 1f, "...where 100 newton meters a radian holds 12");
        }

        // A box of 2 kilograms hung by a SpringJoint of 200 a meter stretches it by its weight, 24 newtons, 0.12 meters,
        // and the joint's Tolerance, 0.025, which PhysX's spring pulls from, as Unity's twin does; and a capsule on a CharacterJoint at its end swings down to its 30 degree limit
        [UnityTest]
        public IEnumerator ASpringAndACharacterJointHangAsUnitysOwnDo()
        {
            var (hung, own) = Twins("Hung");
            var (limb, ownLimb) = Twins("Limb");
            yield return Until(() => Shown(hung) && Shown(limb), 30, "the match to show the hung box and the limb");
            foreach (var item in new[] { hung, own, limb, ownLimb }) yield return Resting(item, 20, item.name);
            float Down(GameObject item) => Vector3.Angle(Vector3.right, item.transform.right) * -Mathf.Sign(item.transform.right.y);
            Debug.Log($"[measured] the hung box rests at {hung.transform.position.ToString("F4")}, Unity's at {own.transform.position.ToString("F4")}; " +
                      $"the limb at {Down(limb):F3} degrees, Unity's at {Down(ownLimb):F3}");
            Assert.AreEqual(8 - 0.12f - 0.025f, hung.transform.position.y, 0.005f, "the spring stretches by its weight and its Tolerance");
            Assert.AreEqual(own.transform.position.y, hung.transform.position.y, 0.005f, "...as Unity's does");
            Assert.AreEqual(30f, Down(limb), 2f, "the limb hangs at its swing limit, 30 degrees down");
            Assert.AreEqual(Down(ownLimb), Down(limb), 2f, "...as Unity's does");
            Assert.Less(Mathf.Abs(limb.transform.right.z), 0.05f, "...in the plane it fell in");
        }

        // Two boxes welded by a FixedJoint fall onto the floor as one, half a meter apart throughout; a box on a
        // ConfigurableJoint that lets it slide along its y a meter falls that meter and stops; and a box welded to the
        // world stays where it is; each as Unity's twin
        [UnityTest]
        public IEnumerator WeldsAndASliderHoldAsUnitysOwnDo()
        {
            var (first, own) = Twins("Welded");
            var (second, ownSecond) = Twins("WeldedTo");
            var (slider, ownSlider) = Twins("Slider");
            var (held, ownHeld) = Twins("Held");
            yield return Until(() => Shown(first) && Shown(second) && Shown(slider) && Shown(held), 30, "the match to show the welded boxes, the slider and the held box");
            var apart = 0f;
            var started = Time.realtimeSinceStartup;
            while (first.transform.position.y > 0.6f || own.transform.position.y > 0.6f)
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"the welded boxes didn't land in 20 seconds: at {first.transform.position} and {own.transform.position}");
                yield return null;
                apart = Mathf.Max(apart, Mathf.Abs(Vector3.Distance(first.transform.position, second.transform.position) - 1.5f));
            }
            foreach (var item in new[] { first, own, slider, ownSlider }) yield return Resting(item, 20, item.name);
            Debug.Log($"[measured] the welded boxes rest at {first.transform.position.ToString("F4")} and {second.transform.position.ToString("F4")}, " +
                      $"off by {apart:F4} at most falling; the slider at {slider.transform.position.ToString("F4")}, Unity's at {ownSlider.transform.position.ToString("F4")}; " +
                      $"the held box at {held.transform.position.ToString("F4")}");
            Assert.Less(apart, 0.01f, "the weld holds the boxes 1.5 meters apart as they fall");
            Assert.AreEqual(0.5f, first.transform.position.y, 0.01f, "they rest on the floor");
            Assert.AreEqual(first.transform.position.y, second.transform.position.y, 0.01f, "...level");
            Assert.Less(Quaternion.Angle(first.transform.rotation, second.transform.rotation), 0.5f, "...turned alike");
            Assert.AreEqual(1.5f, second.transform.position.x - first.transform.position.x, 0.01f, "...the second where it was of the first");
            Assert.AreEqual(ownSecond.transform.position.x - own.transform.position.x, second.transform.position.x - first.transform.position.x, 0.01f, "...as Unity's are");
            Assert.AreEqual(7f, slider.transform.position.y, 0.02f, "the slider falls its meter and stops");
            Assert.Less(Vector2.Distance(new Vector2(-2, -12), new Vector2(slider.transform.position.x, slider.transform.position.z)), 1e-3f, "...along y alone");
            Assert.Less(Quaternion.Angle(Quaternion.identity, slider.transform.rotation), 0.5f, "...unturned");
            Assert.AreEqual(ownSlider.transform.position.y, slider.transform.position.y, 0.02f, "...as Unity's does");
            Assert.Less(Vector3.Distance(new Vector3(1, 8, -12), held.transform.position), 1e-3f, "the box welded to the world stays where it is");
            Assert.Less(Vector3.Distance(new Vector3(1, 8, -10.5f), ownHeld.transform.position), 0.01f, "...as Unity's does");
        }

        // A ConfigurableJoint's drives, each joint to the world at its object's middle: a
        // stick hinged about x driven toward a Target Rotation of 30 degrees about x, a box sliding along x toward a Target
        // Position of half a meter, a stick on a ball joint in Slerp mode toward 20 degrees about x then 25 about z, and a
        // stick hinged about z whose drive and target of 45 degrees the game's code sets (Raiser) and reads back. Each
        // comes to rest at its target, the way Unity's twin does, which is which way Unity's targets turn and move
        [UnityTest]
        public IEnumerator ADrivenHingeAndSliderReachTheirTargetsAsUnitysOwnDo()
        {
            var (hinge, ownHinge) = Twins("DrivenHinge");
            var (slider, ownSlider) = Twins("DrivenSlider");
            var (swung, ownSwung) = Twins("DrivenBall");
            var (raised, ownRaised) = Twins("Raised");
            var raiser = raised.GetComponent<Raiser>();
            Assert.IsNotNull(raiser, "the simulated Raised has a Raiser (Assets/Editor/Setup.cs)");
            yield return Until(() => Shown(hinge) && Shown(slider) && Shown(swung) && Shown(raised), 30, "the match to show the driven joints");
            yield return Until(() => raiser.ticks > 2, 10, "the raiser's code to set its drive");
            foreach (var item in new[] { hinge, ownHinge, swung, ownSwung, raised, ownRaised }) yield return StillTurned(item, 20, item.name);
            foreach (var item in new[] { slider, ownSlider }) yield return Resting(item, 20, item.name);
            float About(GameObject item, Vector3 axis) => Vector3.SignedAngle(Vector3.up, item.transform.up, axis);
            float Slid(GameObject item) => item.transform.position.x - 7;
            var target = Quaternion.Euler(20, 0, 0) * Quaternion.Euler(0, 0, 25);
            Debug.Log($"[measured] the driven hinge rests at {About(hinge, Vector3.right):F3} degrees about x, Unity's at {About(ownHinge, Vector3.right):F3}; " +
                      $"the slider at {Slid(slider):F4} along x, Unity's at {Slid(ownSlider):F4}; the ball's stick turned {swung.transform.rotation.ToString("F4")}, " +
                      $"Unity's {ownSwung.transform.rotation.ToString("F4")}, {Quaternion.Angle(swung.transform.rotation, ownSwung.transform.rotation):F3} degrees apart; " +
                      $"the raised stick at {About(raised, Vector3.forward):F3} degrees about z, Unity's at {About(ownRaised, Vector3.forward):F3}");
            Assert.AreEqual(30f, Mathf.Abs(About(hinge, Vector3.right)), 0.5f, "the hinge turns 30 degrees about x, to its target");
            Assert.AreEqual(About(ownHinge, Vector3.right), About(hinge, Vector3.right), 0.5f, "...the way Unity's does");
            Assert.AreEqual(0.5f, Mathf.Abs(Slid(slider)), 0.01f, "the slider moves half a meter along x, to its target");
            Assert.AreEqual(Slid(ownSlider), Slid(slider), 0.01f, "...the way Unity's does");
            Assert.Less(Vector2.Distance(new Vector2(8, -12), new Vector2(slider.transform.position.y, slider.transform.position.z)), 1e-3f, "...along x alone");
            Assert.AreEqual(Quaternion.Angle(Quaternion.identity, target), Quaternion.Angle(Quaternion.identity, swung.transform.rotation), 0.5f,
                "the ball joint's stick turns as far as its target");
            Assert.Less(Quaternion.Angle(ownSwung.transform.rotation, swung.transform.rotation), 1f, "...the way Unity's does");
            Assert.AreEqual(45f, Mathf.Abs(About(raised, Vector3.forward)), 0.5f, "the code's drive turns the stick 45 degrees about z, to its target");
            Assert.AreEqual(About(ownRaised, Vector3.forward), About(raised, Vector3.forward), 0.5f, "...the way Unity's does");
            Assert.AreEqual(50f, raiser.spring, 0f, "the code reads its drive's spring back");
            Assert.AreEqual(Mathf.Sin(22.5f * Mathf.Deg2Rad), raiser.target.x, 1e-5f, "...and its target");
        }

        // Waits until `item` stays within a fifth of a degree of how it's turned for half a second, by the clock
        static IEnumerator StillTurned(GameObject item, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            var turn = item.transform.rotation;
            var still = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - still < 0.5f)
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what} to stop turning; it's at {item.transform.rotation.eulerAngles}");
                yield return null;
                if (Quaternion.Angle(turn, item.transform.rotation) > 0.2f)
                {
                    turn = item.transform.rotation;
                    still = Time.realtimeSinceStartup;
                }
            }
        }

        // Plain C# sees the simulation's body: a plain script's reads of the ball's PurrRigidbody
        // (Gauge, each frame) are the match's, which the package's class answers from the frame: falling, a velocity
        // down and a place where the frame shows the ball; at rest, asleep and still
        [UnityTest]
        public IEnumerator PlainCodeReadsTheBallsRigidbodyAsTheMatchHasIt()
        {
            var gauge = GameObject.Find("Gauge")?.GetComponent<Gauge>();
            Assert.IsNotNull(gauge, "the Physics scene has a Gauge watching the ball (Assets/Editor/Setup.cs)");
            var body = ball.GetComponent<PurrRigidbody>();
            Assert.AreSame(body, gauge.watched);
            Assert.IsFalse(body.isKinematic, "plain C# reads the match's, a dynamic body");
            yield return Until(() => gauge.speed.y < -2, 20, "the gauge to read the ball falling faster than 2 meters a second");
            Assert.IsFalse(gauge.kinematic, "the gauge reads the match's body, which isn't kinematic");
            Assert.AreEqual(ball.transform.position.y, gauge.at.y, 0.5f, "the gauge reads the ball's place where the frame shows it, give or take a tick");
            Assert.AreEqual(0f, gauge.at.x, 1e-3f);
            yield return Resting(ball, 20, "the ball");
            yield return Until(() => gauge.asleep, 10, "the gauge to read the resting ball asleep");
            Assert.AreEqual(0f, gauge.speed.magnitude, 1e-3f, "asleep, the ball is still");
            Assert.AreEqual(0.5f, gauge.at.y, 0.01f, "...on the floor");
            Assert.Greater(gauge.fastest, 5f, "the gauge read the fall's speed, which a 9.5 meter fall by gravity of 12 makes 15 meters a second");
        }

        // A plain script's push of the simulated ball (Gauge.Shove, AddForce) is left undone, as on every machine, and
        // said once in the game, about the ball's PurrRigidbody, with what to write instead: the ball rests where it is
        [UnityTest]
        public IEnumerator PlainCodeCantPushASimulatedBody()
        {
            var gauge = GameObject.Find("Gauge").GetComponent<Gauge>();
            yield return Resting(ball, 20, "the ball");
            var at = ball.transform.position;
            LogAssert.Expect(LogType.Error, new Regex(@"^Plain C# can't call AddForce on Ball's PurrRigidbody, which simulated physics moves\..*\[Simulate\] method.*GetComponent<PurrRigidbody>\(\)"));
            gauge.Shove();
            gauge.Shove();
            for (var i = 0; i < 20; i++) yield return null;
            Assert.AreEqual(at.y, ball.transform.position.y, 1e-3f, "the ball stays at rest: an impulse of 50 up would have thrown it");
            Assert.IsNull(ball.GetComponent<Rigidbody>(), "Unity's own physics has no body for it still");
            LogAssert.NoUnexpectedReceived();
        }

        // A plain script's OnCollisionEnter on the simulated ball (Clink), which Unity's physics never sends: the runner
        // says so once as the ball shows its entity, in the editor, with the marked method to write in the ball's
        // simulated class. Nothing else in the scene is said (the crate's Landing is on what UnityOnlyPhysics keeps
        // Unity's; the coin's are marked)
        [UnityTest]
        public IEnumerator APlainScriptsTouchMessageOnASimulatedObjectIsSaid()
        {
            var said = new List<string>();
            void Heard(string text, string trace, LogType type)
            {
                if (type == LogType.Warning && text.Contains("never runs, because simulated physics moves")) said.Add(text);
            }
            Application.logMessageReceived += Heard;
            try
            {
                yield return StartWith(null, true);
            }
            finally
            {
                Application.logMessageReceived -= Heard;
            }
            Assert.AreEqual(1, said.Count, "one touch message is said" + string.Concat(said.Select(s => "\n" + s)));
            StringAssert.StartsWith("Purr: Clink.OnCollisionEnter on Ball never runs, because simulated physics moves", said[0]);
            StringAssert.Contains("[On<Events.Touched>, Local] void OnCollisionEnter(Collision collision)", said[0], "it says what to write");
            yield return Resting(ball, 20, "the ball");
            Assert.AreEqual(0, ball.GetComponent<Clink>().heard, "the ball landed on the floor, and Unity sent the plain script nothing");
        }

        // Unity's physics steps as the project has it, the game running or not: the runner never sets its mode, and no
        // setting of the runner's is about it. Whether Unity syncs moved colliders as it's asked is the mirror's
        // WhenAsked alone, and comes back as the project had it once the game ends
        [UnityTest]
        public IEnumerator UnitysPhysicsStepsAsTheProjectHasIt()
        {
            Assert.AreEqual(SimulationMode.FixedUpdate, modeBefore, "the project's own physics steps by itself (ProjectSettings/DynamicsManager.asset)");
            Assert.AreEqual(modeBefore, Physics.simulationMode, "...and still does while the game runs");
            Assert.AreEqual(PhysicsMirror.Off, runner.physicsMirror, "the runner's mirror is Off unless it's set");
#pragma warning disable CS0618
            Assert.AreEqual(syncBefore, Physics.autoSyncTransforms, "Off asks nothing of Unity's physics");
            yield return StartWith(PhysicsMirror.WhenAsked, true);
            yield return null;
            Assert.AreEqual(modeBefore, Physics.simulationMode, "the mirror on, Unity's physics still steps as the project has it");
            Assert.IsTrue(Physics.autoSyncTransforms, "the mirror is WhenAsked: Unity syncs moved colliders as a query asks");
            Object.Destroy(runner.gameObject);
            yield return null;
            Assert.AreEqual(modeBefore, Physics.simulationMode);
            Assert.AreEqual(syncBefore, Physics.autoSyncTransforms);
#pragma warning restore CS0618
        }

        // The mirror Off, as the runner has it unless it's set: the colliders of what the match moves are off for
        // Unity's physics (the ball's, both boxes of the L, a spawned rock's, the kinematic lift's), and those with no
        // body, which are scenery, are as the scene has them (the floor's on, the hatch's off as the Inspector has it).
        // What UnityOnlyPhysics keeps is left alone. So a plain ray down onto the ball passes it and meets the floor
        [UnityTest]
        public IEnumerator TheMirrorOffTurnsABodysCollidersOffAndLeavesScenerys()
        {
            Assert.AreEqual(PhysicsMirror.Off, runner.physicsMirror, "the runner's mirror is Off unless it's set");
            Assert.IsFalse(ball.GetComponent<SphereCollider>().enabled, "the ball has a PurrRigidbody: its collider is off for Unity's physics");
            var l = GameObject.Find("L");
            yield return Until(() => Shown(l), 30, "the match to show the L");
            Assert.IsTrue(l.GetComponents<BoxCollider>().Length == 2 && l.GetComponents<BoxCollider>().All(c => !c.enabled), "each collider of a body is off");
            var lift = GameObject.Find("Lift");
            yield return Until(() => Shown(lift), 30, "the match to show the lift");
            Assert.IsFalse(lift.GetComponent<BoxCollider>().enabled, "a kinematic body is the match's to move too");
            Assert.IsTrue(floor.GetComponent<BoxCollider>().enabled, "the floor has no body: scenery, the match's and Unity's both");
            Assert.IsFalse(GameObject.Find("Hatch").GetComponent<BoxCollider>().enabled, "scenery is as the scene has it: the hatch's box is off in the Inspector");
            Assert.IsTrue(crate.GetComponent<BoxCollider>().enabled, "what UnityOnlyPhysics keeps is Unity's, and left alone");
            Assert.IsTrue(unityL.GetComponents<BoxCollider>().All(c => c.enabled));
            Assert.IsTrue(runner.SendCommand("Yard.Dropper_Drop", IdOf(dropper), new object[] { new Vector3(2, 3, 2), 1 }));
            GameObject rock = null;
            yield return Until(() => (rock = Rocks().Find(r => Shown(r))) != null, 10, "a rock");
            Assert.IsFalse(rock.GetComponent<SphereCollider>().enabled, "a spawned prefab's body too");
            yield return Resting(ball, 20, "the ball");
            Assert.IsTrue(Physics.Raycast(new Vector3(0, 50, 0), Vector3.down, out var hit, 100), "the ray down meets something");
            Assert.AreSame(floor.GetComponent<BoxCollider>(), hit.collider, "the ray passes the ball, which Unity's physics doesn't see, and meets the floor");
            Assert.AreEqual(0f, hit.point.y, 1e-4f);
        }

        // A Rigidbody of the project's own that a script makes while the game runs (debris, with no UnityOnlyPhysics and
        // no entity) falls by Unity's physics, which steps as the project has it, onto the match's scenery, the mirror
        // Off: a box beside the ball rests on the floor, and one dropped onto the resting ball passes through it, which
        // Unity's physics doesn't see, to the floor as well
        [UnityTest]
        public IEnumerator AUnityRigidbodyOfTheProjectsOwnFallsOntoTheMatchsScenery()
        {
            Assert.AreEqual(PhysicsMirror.Off, runner.physicsMirror);
            yield return Resting(ball, 20, "the ball");
            Assert.AreEqual(0.5f, ball.transform.position.y, 0.01f, "the ball rests on the floor");
            var made = new List<GameObject>();
            try
            {
                foreach (var (name, at) in new[] { ("Debris", new Vector3(3, 4, 3)), ("DebrisOverTheBall", new Vector3(0, 4, 0)) })
                {
                    var debris = new GameObject(name);
                    debris.transform.position = at;
                    debris.AddComponent<BoxCollider>();
                    debris.AddComponent<Rigidbody>();
                    made.Add(debris);
                }
                foreach (var debris in made)
                {
                    yield return Resting(debris, 20, debris.name);
                    Assert.AreEqual(0.5f, debris.transform.position.y, 0.02f, $"{debris.name}, a box a meter high, rests with its center half a meter above the floor");
                    Assert.IsFalse(debris.GetComponent<Rigidbody>().isKinematic, "the runner leaves a Rigidbody of Unity's own as it is");
                }
                Assert.AreEqual(0.5f, ball.transform.position.y, 0.01f, "the match's ball is where it was: Unity's body touched nothing of it");
                Assert.AreEqual(0f, ball.transform.position.x, 1e-3f);
            }
            finally
            {
                foreach (var debris in made) Object.Destroy(debris);
            }
        }
        static List<GameObject> Rocks()
        {
            var rocks = new List<GameObject>();
            foreach (var view in SceneObjects.All<PurrEntity>())
            {
                if (view.name.StartsWith("Rock")) rocks.Add(view.gameObject);
            }
            return rocks;
        }

        // What the mirror costs, each way, in one sitting: (a) EveryFrame, a Physics.SyncTransforms() in each frame that
        // placed a collider; (b) WhenAsked, Physics.autoSyncTransforms on while the match plays, and nothing of ours;
        // (c) neither, the colliders on and nothing synced (WhenAsked with autoSyncTransforms turned off after the
        // runner's first frame: a measure, no setting); and Off, the colliders off. Each with 300 rocks falling and at
        // rest, a frame with no plain query and one with a plain Physics.Raycast down onto a rock, by a script after
        // the runner: the runner's Update a frame, and the ray's own time (what it pays to sync, where Unity syncs as
        // it's asked). Nothing steps Unity's physics (no Unity-only body). Three rounds, the ways in turn, each frame's
        // time pooled: the median, which a hitch of the machine's doesn't move, and the mean beside it. Measured and
        // said, not judged, but for what each way must be: (a) and (b)'s ray hits the rock where the frame shows it.
        [UnityTest]
        public IEnumerator WhatTheMirrorCostsEachWay()
        {
            var ways = new[] { "a", "b", "c", "off" };
            var samples = new Dictionary<string, List<double>[]>();
            var rolling = new Dictionary<string, List<int>>();
            foreach (var way in ways)
            {
                samples[way] = new List<double>[6];
                for (var i = 0; i < 6; i++) samples[way][i] = new List<double>();
                rolling[way] = new List<int>();
            }
            for (var round = 0; round < 3; round++)
            {
                foreach (var way in ways)
                {
                    yield return StartWith(way == "a" ? PhysicsMirror.EveryFrame : way == "off" ? PhysicsMirror.Off : PhysicsMirror.WhenAsked, false);
                    yield return null;
#pragma warning disable CS0618 // Deprecated from 6000.6 on, and still what it was: the runner's WhenAsked is this setting
                    if (way == "c") Physics.autoSyncTransforms = false;
                    Assert.AreEqual(way == "b", Physics.autoSyncTransforms, "Unity syncs as it's asked only where the mirror is WhenAsked");
#pragma warning restore CS0618
                    Assert.IsTrue(runner.SendCommand("Yard.Dropper_Drop", IdOf(dropper), new object[] { new Vector3(-6, 3, -5), 300 }));
                    yield return Until(() => Rocks().Count == 300 && Rocks().TrueForAll(Shown), 20, "300 rocks");
                    // A rock of the drop's far corner, away from the ball
                    var rock = Rocks().Find(r => r.transform.position.x < -4 && r.transform.position.z < -3);
                    Assert.AreEqual(way != "off", rock.GetComponent<SphereCollider>().enabled, "the mirror keeps a rock's collider on, Off turns it off");
                    var first = runner.packet.Tick;
                    // Falling (3 meters, less their radius, about 27 ticks): 6 ticks with no query, 6 with one
                    var measured = samples[way];
                    var check = way == "a" || way == "b";
                    yield return Frames(6, false, check, null, measured, 0);
                    yield return Frames(6, true, check, rock, measured, 1);
                    Assert.Less(rock.transform.position.y, 2.9f, "the rock was falling as it was measured");
                    Assert.Less(runner.packet.Tick, first + 27, "the rocks were falling as they were measured");
                    // At rest: four seconds after the drop, when the pile is still but for a few balls that roll on (a
                    // sphere on a plane, with no rolling resistance): counted, and few, a fifth at most. Which roll on is
                    // the pile's chaos and the order of the scene's bodies: one build counted 10 on one
                    // scene, 20 on it with one more ball and every object made again, and 38 on the
                    // one with the Hill terrain, 60 meters from the pile
                    yield return Until(() => runner.packet.Tick >= first + 200, 20, "4 seconds of the match");
                    var places = new Dictionary<GameObject, Vector3>();
                    foreach (var r in Rocks()) places[r] = r.transform.position;
                    yield return Frames(10, false, check, null, measured, 3);
                    yield return Frames(10, true, check, rock, measured, 4);
                    var moved = Rocks().FindAll(r => places[r] != r.transform.position).Count;
                    Assert.LessOrEqual(moved, 60, "the rocks were at rest as they were measured, but for a few that roll on");
                    rolling[way].Add(moved);
                }
            }
            foreach (var way in ways)
            {
                var m = samples[way];
                string said(List<double> s) => $"{Median(s):F0} (mean {s.Average():F0}, {s.Count} frames)";
                var name = way == "a" ? "(a) EveryFrame" : way == "b" ? "(b) WhenAsked" : way == "c" ? "(c) neither" : "Off";
                Debug.Log($"[measured] the mirror {name}, Unity {Application.unityVersion}, 300 rocks, the median of each frame's microseconds: falling, the runner's frame {said(m[0])} with no query, {said(m[1])} with one ray, the ray {said(m[2])}; at rest ({string.Join(", ", rolling[way])} rocks of 300 still rolling), {said(m[3])}, {said(m[4])}, the ray {said(m[5])}");
            }
        }

        static double Median(List<double> samples)
        {
            var sorted = new List<double>(samples);
            sorted.Sort();
            return sorted.Count == 0 ? 0 : sorted.Count % 2 == 1 ? sorted[sorted.Count / 2] : (sorted[sorted.Count / 2 - 1] + sorted[sorted.Count / 2]) / 2;
        }

        // The runner's Update over the frames of `ticks` ticks, each frame's microseconds into measured[at], and with
        // `query` a ray down onto `rock` a frame, after the runner, each one's into measured[at + 1]. With `check` the
        // ray must hit the rock where the frame shows it, as the mirror keeps it
        IEnumerator Frames(int ticks, bool query, bool check, GameObject rock, List<double>[] measured, int at)
        {
            var start = new GameObject("Frame start").AddComponent<PhysicsFrameStart>();
            var end = new GameObject("Frame end").AddComponent<PhysicsFrameEnd>();
            PhysicsQuery probe = null;
            if (query)
            {
                probe = new GameObject("Query").AddComponent<PhysicsQuery>();
                probe.Rock = rock;
                probe.Checked = check;
            }
            PhysicsFrame.Samples.Clear();
            PhysicsQuery.Samples.Clear();
            PhysicsQuery.Missed = null;
            var first = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= first + ticks, 20, $"{ticks} ticks");
            Object.Destroy(start.gameObject);
            Object.Destroy(end.gameObject);
            if (probe != null) Object.Destroy(probe.gameObject);
            Assert.Greater(PhysicsFrame.Samples.Count, 0);
            foreach (var took in PhysicsFrame.Samples) measured[at].Add(took * 1e6 / Stopwatch.Frequency);
            if (!query) yield break;
            Assert.IsNull(PhysicsQuery.Missed, PhysicsQuery.Missed);
            Assert.Greater(PhysicsQuery.Samples.Count, 0);
            foreach (var took in PhysicsQuery.Samples) measured[at + 1].Add(took * 1e6 / Stopwatch.Frequency);
        }
    }

    static class PhysicsFrame
    {
        public static long Started;
        public static readonly List<long> Samples = new List<long>();
    }

    // A plain script's query, a frame, after the runner has placed the frame's objects: a ray down onto a rock, timed,
    // and where Checked, held to where the frame shows the rock
    public class PhysicsQuery : MonoBehaviour
    {
        public static readonly List<long> Samples = new List<long>();
        public static string Missed;
        public GameObject Rock;
        public bool Checked;

        void Update()
        {
            var at = Rock.transform.position;
            var from = new Vector3(at.x, 50, at.z);
            var started = Stopwatch.GetTimestamp();
            var hit = Physics.Raycast(from, Vector3.down, out var found, 100);
            Samples.Add(Stopwatch.GetTimestamp() - started);
            if (!Checked || Missed != null) return;
            if (!hit) Missed = "the ray down onto a rock hit nothing";
            else if (Math.Abs(found.point.y - (at.y + 0.25f)) > 1e-3f) Missed = $"the ray down onto a rock hit at {found.point.y}, where the frame shows the rock's top at {at.y + 0.25f}";
        }
    }

    // Just before the runner's Update (-10000) and just after it, as MatchTests' FrameStart and FrameEnd
    [DefaultExecutionOrder(-10001)]
    public class PhysicsFrameStart : MonoBehaviour
    {
        void Update() => PhysicsFrame.Started = Stopwatch.GetTimestamp();
    }

    [DefaultExecutionOrder(-9999)]
    public class PhysicsFrameEnd : MonoBehaviour
    {
        void Update()
        {
            if (PhysicsFrame.Started == 0) return;
            PhysicsFrame.Samples.Add(Stopwatch.GetTimestamp() - PhysicsFrame.Started);
        }
    }
}
