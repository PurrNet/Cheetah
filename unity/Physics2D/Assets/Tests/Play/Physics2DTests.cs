// The package's PurrRigidbody2D and Unity's 2D colliders as the simulation's 2D physics, played in Unity.
// The Physics2D scene's objects but one have no script of
// the game's: a floor with a BoxCollider2D, a ball with a CircleCollider2D and a PurrRigidbody2D, and a crate with a
// BoxCollider2D and a PurrRigidbody2D on a ramp turned 30 degrees; beside each the same with Unity's own Rigidbody2D,
// which UnityOnlyPhysics keeps Unity's and Unity's 2D physics moves; a statue with a PolygonCollider2D; a box the
// game's Kicker2D pushes through its PurrRigidbody2D, and another its Tugger2D pulls
// through a PurrRigidbody2D the Inspector gave it; and static scenery the game's Looker2D asks about with Unity's Physics2D
// ("Unity's Physics2D queries"), a ledge of it on a layer of its own; a coin, a trigger the ball falls through, whose
// Coin2D hears the simulation's trigger messages, and the ball's Lander2D its landing, held to what Unity's own ball's
// plain Landing2D hears ("Unity's 2D collision and trigger messages"); and what a platformer has next, each beside its
// Unity twin: a ball of a bouncy PhysicsMaterial2D, a block falling into a cup of a PolygonCollider2D and a ball in a
// frame's hole, a crate of a slippery material sliding down a slope of an EdgeCollider2D ("Polygons, edges and
// materials"), a crate whose Dropper2D turns its collider off to drop through its platform and on again to land ("A
// collider turned off"), and crates whose Jumper2D sends them through a one-way platform and a wall one-way to its left
// (Unity's PlatformEffector2D, the Box2D package's OneWay); and a rig of each 2D joint ("Joints"). purr baked each
// into the Box2D package's components (compiler/cli/unity_physics2d.inc), each collider on its layer, the project's
// settings into the match's tick, gravity and layers, and added Box2D to the build with no line of purr.packages. Each
// test starts the scene and a runner of its own. What it watches it waits for, ticks of the match and steps of Unity's
// own physics, never a time of the clock: a busy machine's frame can be a second long, and runs up to 8 of the match's
// ticks (purr drops the rest of that time) and a third of a second of Unity's steps, of which the frame shows the last
// alone. The clock only limits how long a test waits.

using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;
using PurrRigidbody2D = PurrNet.Cheetah.PurrRigidbody2D;
using PurrHingeJoint2D = PurrNet.Cheetah.PurrHingeJoint2D;
using PurrDistanceJoint2D = PurrNet.Cheetah.PurrDistanceJoint2D;
using PurrSpringJoint2D = PurrNet.Cheetah.PurrSpringJoint2D;
using PurrSliderJoint2D = PurrNet.Cheetah.PurrSliderJoint2D;
using PurrWheelJoint2D = PurrNet.Cheetah.PurrWheelJoint2D;
using PurrFixedJoint2D = PurrNet.Cheetah.PurrFixedJoint2D;

namespace Yard2D.Tests
{
    public class Physics2DTests
    {
        const string Scene = "Assets/Scenes/Physics2D.unity";
        const float TickSeconds = 1f / Runners.TickRate;
        const float Gravity = 12; // ProjectSettings/Physics2DSettings.asset: Gravity, which purr read as the match's
        static readonly Vector2 DownTheRamp = new Vector2(-Mathf.Cos(30 * Mathf.Deg2Rad), -Mathf.Sin(30 * Mathf.Deg2Rad));

        PurrRunner runner;
        GameObject ball, floor, crate, unityBall, unityCrate;
        SimulationMode2D modeBefore;
        bool syncBefore;
        int[] unitysMatrix;

        // Unity's own 2D Layer Collision Matrix, as the project has it before any test runs
        [OneTimeSetUp]
        public void KeepUnitysSettings() => unitysMatrix = Enumerable.Range(0, 32).Select(layer => Physics2D.GetLayerCollisionMask(layer)).ToArray();

        // Puts back each Unity-wide 2D physics setting a twin changes, which no scene load does: the Layer Collision
        // Matrix, which Setting2D's `Physics2D.IgnoreLayerCollision(9, 0)` changes for the rest of the editor's run. The
        // simulation's is the match's own, and starts again with each match
        void PutBackUnitysSettings()
        {
            for (int layer = 0; layer < unitysMatrix.Length; layer++)
                Physics2D.SetLayerCollisionMask(layer, unitysMatrix[layer]);
        }

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            modeBefore = Physics2D.simulationMode;
#pragma warning disable CS0618 // Deprecated as 3D's is, and still what it was
            syncBefore = Physics2D.autoSyncTransforms;
#pragma warning restore CS0618
            yield return StartWith(null, true);
        }

        // The scene and a runner of its own, with the mirror as `mirror` says (null: the runner's default, Off). Without
        // `unityOnly` what UnityOnlyPhysics keeps Unity's is off from the start, and the test stops Unity's own 2D step
        // for its length (a step syncs every moved collider by itself, and the runner leaves Unity's physics stepping as
        // the project has it): what a query finds is then the mirror's doing alone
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
            unityBall = GameObject.Find("UnityBall");
            unityCrate = GameObject.Find("UnityCrate");
            Assert.IsNotNull(ball, "the Physics2D scene has a Ball (Assets/Editor/Setup.cs)");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            if (!unityOnly)
            {
                foreach (var only in SceneObjects.All<UnityOnlyPhysics>()) only.gameObject.SetActive(false);
            }
            Physics2D.simulationMode = unityOnly ? modeBefore : SimulationMode2D.Script;
            // As Play does (MatchTests): a runner for the scene, its mirror as the test says, before its first frame
            // shows anything
            var made = Runners.Make();
            if (mirror != null) made.physicsMirror = mirror.Value;
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(ball) && Shown(floor) && Shown(crate), 30, "the match to show the ball, the floor and the crate");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            Physics2D.simulationMode = modeBefore;
            PutBackUnitysSettings();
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

        // Waits until `item` stays within a millimeter of where it is for half a second of the game's time (Time.time,
        // which a frame moves on by a third of a second at most, as Unity's physics) and ten frames at least
        static IEnumerator Resting(GameObject item, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            var at = item.transform.position;
            var still = Time.time;
            var frames = 0;
            while (Time.time - still < 0.5f || frames < 10)
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what} to come to rest; it's at {item.transform.position}");
                yield return null;
                frames++;
                if (Vector3.Distance(at, item.transform.position) > 1e-3f)
                {
                    at = item.transform.position;
                    still = Time.time;
                    frames = 0;
                }
            }
        }

        // What Unity's own physics makes of an object at each of its steps, as the step ends (WaitForFixedUpdate): a
        // frame shows the last of the steps it ran, and a long one runs many
        sealed class Steps : MonoBehaviour
        {
            public Func<double> along;
            public readonly List<(double time, double at)> seen = new List<(double, double)>();

            IEnumerator Start()
            {
                // The time by counting the steps, each as long as the next: Time.fixedTime comes uneven where a test
                // before has set Time.captureDeltaTime
                for (var step = 1; ; step++)
                {
                    yield return new WaitForFixedUpdate();
                    seen.Add((step * (double)Time.fixedDeltaTime, along()));
                }
            }
        }

        // The least squares of y = A x0 + B x1 + C x2 over the samples given, through the normal equations: m[i, j] =
        // sum of x_i x_j, v[i] = sum of x_i y, solved by Gaussian elimination with the largest pivot
        sealed class Fit
        {
            readonly double[,] m = new double[3, 3];
            readonly double[] v = new double[3];
            public int Samples;

            public void Add(double x0, double x1, double x2, double y)
            {
                var x = new[] { x0, x1, x2 };
                for (var i = 0; i < 3; i++)
                {
                    for (var j = 0; j < 3; j++) m[i, j] += x[i] * x[j];
                    v[i] += x[i] * y;
                }
                Samples++;
            }

            public double[] Solve()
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
        }

        // The acceleration of two things moving as `along` says, each frame until `until` says they're both done: the
        // simulation's `item` and Unity's own `unity`, while `along` of each is within `from` and `to`, in meters a
        // second each second.
        //
        // How it's read of the simulation's from what the frames show. At whole ticks n the place is p(n) = A + B n +
        // C n^2, C = acceleration dt^2 / 2, exactly, for any integrator that steps a constant acceleration (Box2D's
        // substeps among them). A frame shows the ticks blended (the runtime's tick interpolation): (1 - a) p(n - 1) +
        // a p(n), for the packet's Tick n and Alpha a, which is A + B s + C (s^2 + a (1 - a)) at s = n - 1 + a. So every
        // frame of the move is a sample of a line in (1, s, s^2 + a (1 - a)), and the least squares of all of them give
        // C: a tick of another length than the one assumed here, or another acceleration, gives another one.
        //
        // Unity's own, which its 2D physics moves at each fixed step with no blend (its Rigidbody2D's interpolation
        // None), is a sample of A + B t + C t^2 at the fixed step's time t, taken as each step ends (Steps), C the
        // acceleration's half
        IEnumerator Accelerations(GameObject item, GameObject unity, Func<GameObject, double> along, double from, double to,
                                  Func<bool> until, float seconds, string what, double[] measured)
        {
            var simulated = new Fit();
            var unitys = new Fit();
            var ticks = new HashSet<uint>();
            var steps = new HashSet<double>();
            var own = unity.AddComponent<Steps>();
            own.along = () => along(unity);
            var started = Time.realtimeSinceStartup;
            while (!until())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}; it's at {item.transform.position} and Unity's at {unity.transform.position}");
                yield return null;
                var y = along(item);
                if (y > from && y < to)
                {
                    double a = runner.packet.Alpha;
                    var s = runner.packet.Tick - 1 + a;
                    simulated.Add(1, s, s * s + a * (1 - a), y);
                    ticks.Add(runner.packet.Tick);
                }
            }
            Object.Destroy(own);
            foreach (var (t, u) in own.seen)
            {
                if (u > from && u < to && steps.Add(t)) unitys.Add(1, t, t * t, u);
            }
            Assert.GreaterOrEqual(ticks.Count, 6, $"the simulation's {what} was seen at six ticks at least");
            Assert.GreaterOrEqual(steps.Count, 6, $"Unity's own {what} was seen at six of its steps at least");
            measured[0] = 2 * simulated.Solve()[2] / (TickSeconds * TickSeconds);
            measured[1] = 2 * unitys.Solve()[2];
            Debug.Log($"[measured] {what}, Unity {Application.unityVersion}: the simulation's {measured[0]:F4} from {simulated.Samples} frames over {ticks.Count} ticks, Unity's own {measured[1]:F4} over {steps.Count} steps");
        }

        // The ball falls by Physics 2D's gravity (ProjectSettings/Physics2DSettings.asset, -12, which purr wrote as the
        // match's: Unity's default is -9.81 and the Box2D package's own -10) at the runner's tick (Runners.cs,
        // 0.025 seconds), as Unity's own ball beside it does by Unity's 2D physics, and both come to rest on the floor
        // with their center half a meter above it
        [UnityTest]
        public IEnumerator TheBallFallsAndRestsAsUnitysOwnDoes()
        {
            Assert.IsNotNull(ball.GetComponent<PurrRigidbody2D>());
            Assert.IsNull(ball.GetComponent<Rigidbody2D>(), "the simulation moves the ball: Unity's own physics has no body for it");
            Assert.AreEqual(modeBefore, Physics2D.simulationMode, "Unity's own 2D physics steps as the project has it while the game runs");
            Assert.IsNull(unityBall.GetComponent<PurrEntity>(), "Unity's ball is no entity");
            Assert.AreEqual(RigidbodyType2D.Dynamic, unityBall.GetComponent<Rigidbody2D>().bodyType, "Unity's ball is Unity's to move");
            var g = new double[2];
            yield return Accelerations(ball, unityBall, o => o.transform.position.y, 2, 9.9,
                () => ball.transform.position.y <= 2 && unityBall.transform.position.y <= 2, 20, "the ball's fall", g);
            Assert.AreEqual(-Gravity, g[0], 0.01, "the match falls by the project's gravity, at the project's tick");
            Assert.AreEqual(-Gravity, g[1], 0.01, "Unity's own falls by the same gravity");

            yield return Resting(ball, 20, "the ball");
            yield return Resting(unityBall, 20, "Unity's ball");
            Debug.Log($"[measured] the balls rest at {ball.transform.position.y:F4}, Unity's own at {unityBall.transform.position.y:F4}");
            Assert.AreEqual(0.5f, ball.transform.position.y, 0.01f, "a ball a meter across rests with its center half a meter above the floor");
            Assert.AreEqual(0f, ball.transform.position.x, 1e-3f);
            Assert.AreEqual(0f, ball.transform.position.z, 1e-6f, "the simulation keeps the Transform's z");
            Assert.AreEqual(unityBall.transform.position.y, ball.transform.position.y, 0.02f, "the two rest as high");
            // The floor never moves: it has no Transform in the match, and stays where Unity has it
            Assert.AreEqual(new Vector3(0, -0.5f, 0), floor.transform.position);
        }

        // A crate on a ramp turned 30 degrees (its body turned, as the bake reads the object's turn about z) slides down
        // it by friction 0.4, Unity's default, which the bake wrote, at g (sin 30 - 0.4 cos 30), turned as the ramp is:
        // as Unity's own crate on Unity's own ramp beside it does. With no friction it would go 6 a second each second,
        // and with the package's own, 0.6, it wouldn't slide at all
        [UnityTest]
        public IEnumerator ACrateSlidesDownTheRampAsUnitysOwnDoes()
        {
            Assert.IsNull(crate.GetComponent<Rigidbody2D>());
            Assert.AreEqual(RigidbodyType2D.Dynamic, unityCrate.GetComponent<Rigidbody2D>().bodyType);
            var starts = new Dictionary<GameObject, Vector2> { [crate] = crate.transform.position, [unityCrate] = unityCrate.transform.position };
            double Down(GameObject o) => Vector2.Dot((Vector2)o.transform.position - starts[o], DownTheRamp);
            var a = new double[2];
            yield return Accelerations(crate, unityCrate, Down, 0.1, 3, () => Down(crate) >= 3 && Down(unityCrate) >= 3, 20, "the crate's slide", a);
            var expected = Gravity * (Mathf.Sin(30 * Mathf.Deg2Rad) - 0.4 * Mathf.Cos(30 * Mathf.Deg2Rad));
            Assert.AreEqual(expected, a[0], 0.05, "the simulation's crate slides by friction 0.4");
            Assert.AreEqual(expected, a[1], 0.05, "Unity's own crate does");
            Assert.AreEqual(a[1], a[0], 0.05, "the two slide alike");
            foreach (var (item, who) in new[] { (crate, "the simulation's crate"), (unityCrate, "Unity's crate") })
            {
                Assert.AreEqual(30f, item.transform.rotation.eulerAngles.z, 0.5f, $"{who} slides turned as the ramp is");
                Assert.Less(Vector3.Angle(Vector3.forward, item.transform.forward), 0.01f, $"{who} turns about z alone");
            }
        }

        static PurrEntityId IdOf(GameObject item) => item.GetComponent<PurrEntity>().entity.id;

        // The game's own code pushes and turns a box through Unity's Rigidbody2D (Kicker2D: GetComponent<Rigidbody2D>()
        // is the body purr baked from the object's): 4 at once along x (ForceMode2D.Impulse) on a box a meter wide of 2
        // kilograms whose Rigidbody2D has no gravity and no damping is 2 meters a second, and 1 of torque at once over its
        // inertia, 2 (1 + 1) / 12, is 3 radians a second, which its code reads in degrees. A twin that UnityOnlyPhysics
        // keeps Unity's gets the same from Unity's own 2D physics, and the two move and turn alike: which also says that
        // Unity's AddTorque is in radians, as the lowering takes it (in degrees the box would turn 3 degrees a second).
        // With Unity's default angular damping, 0.05, the two would be read after different numbers of steps, which
        // slow them differently. Unity adds a Rigidbody2D with the class: the post-processor marks it
        // [RequireComponent(typeof(Rigidbody2D))], from what its code reads
        [UnityTest]
        public IEnumerator TheGamesCodePushesAndTurnsABoxAsUnitysOwnDoes()
        {
            var kicked = GameObject.Find("Kicked");
            Assert.IsNotNull(kicked, "the Physics2D scene has a Kicked box (Assets/Editor/Setup.cs)");
            var kicker = kicked.GetComponent<Kicker2D>();
            var required = typeof(Kicker2D).GetCustomAttributes(typeof(RequireComponent), true).Cast<RequireComponent>().Select(r => r.m_Type0).ToList();
            CollectionAssert.Contains(required, typeof(PurrRigidbody2D), "the post-processor marks Kicker2D [RequireComponent(typeof(PurrRigidbody2D))]");
            yield return Until(() => Shown(kicked), 30, "the match to show the kicked box");
            Assert.IsNull(kicked.GetComponent<Rigidbody2D>(), "the simulation moves the box: Unity's own physics has no body for it");
            var from = kicked.transform.position;
            Assert.AreEqual(0f, kicker.velocity.magnitude, 1e-6f, "the box floats where it is: its Rigidbody2D has no gravity");
            Assert.AreEqual(0f, kicker.spin, 1e-6f);

            // Unity's own twin, far from everything else, as the scene's box is
            var twin = new GameObject("UnityKicked");
            twin.transform.position = new Vector3(40, 8, 0);
            twin.AddComponent<UnityOnlyPhysics>();
            twin.AddComponent<BoxCollider2D>();
            var body = twin.AddComponent<Rigidbody2D>();
            body.useAutoMass = false;
            body.mass = 2;
            body.gravityScale = 0;
            body.angularDamping = 0;
            Assert.AreEqual(0f, kicked.GetComponent<PurrRigidbody2D>().angularDamping, "the scene's box has no damping (Assets/Editor/Setup.cs)");
            Assert.AreEqual(1 / 3f, body.inertia, 1e-4f, "Unity's twin turns as hard as a box a meter wide of 2 kilograms");

            Assert.IsTrue(runner.SendCommand("Yard2D.Kicker2D_Kick", IdOf(kicked), new object[] { new Vector2(4, 0), 1f }));
            body.AddForce(new Vector2(4, 0), ForceMode2D.Impulse);
            body.AddTorque(1, ForceMode2D.Impulse);
            yield return Until(() => kicker.kicks == 1, 10, "the box's code to give the push and the twist");
            // A frame shows a float field blended between two ticks, as it does a place: from two ticks after the one
            // that pushed, both ticks of the blend hold what the push gave
            var pushed = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= pushed + 2, 10, "two ticks after the push");
            Debug.Log($"[measured] the kicked box, Unity {Application.unityVersion}: the simulation's velocity {kicker.velocity.x:F4}, {kicker.velocity.y:F4} and turn {kicker.spin:F4} degrees a second; Unity's own {body.linearVelocity.x:F4}, {body.linearVelocity.y:F4} and {body.angularVelocity:F4}");
            Assert.AreEqual(2f, kicker.velocity.x, 1e-4f, "4 at once over 2 kilograms");
            Assert.AreEqual(0f, kicker.velocity.y, 1e-4f, "no gravity");
            Assert.AreEqual(2f, body.linearVelocity.x, 1e-4f, "Unity's own twin goes as fast");
            Assert.AreEqual(0f, body.linearVelocity.y, 1e-4f);
            Assert.AreEqual(3 * Mathf.Rad2Deg, kicker.spin, 0.01f, "1 at once over the inertia, 1/3, is 3 radians a second, read in degrees");
            Assert.AreEqual(3 * Mathf.Rad2Deg, body.angularVelocity, 0.01f, "Unity's own twin turns as fast: its AddTorque is in radians");
            Assert.AreEqual(body.angularVelocity, kicker.spin, 0.01f, "the two turn alike");
            yield return Until(() => kicked.transform.position.x > from.x + 1, 10, "the box to go a meter along x");
            Assert.AreEqual(from.y, kicked.transform.position.y, 1e-3f, "the box goes along x alone");
            Assert.Greater(kicker.rotation, 0f, "the box turns counterclockwise, as a torque up out of the screen turns Unity's");
            Assert.Greater(body.rotation, 0f);
            Object.Destroy(twin);
        }

        // The game's own code pulls another object's box through a Rigidbody2D the Inspector gave it (Tugger2D.target,
        // the Tugged box's): a reference to the box's entity, which purr baked from the scene. It reads the box's angular
        // damping, the Inspector's quarter, through it each tick, and a pull of 3 at once along -x is a meter and a half a
        // second over its 2 kilograms, which the frames show the box going. Tugger2D has no Rigidbody2D of its own, and
        // Unity is asked to add none
        [UnityTest]
        public IEnumerator TheGamesCodePullsAnotherObjectsBoxThroughTheRigidbody2DTheInspectorGaveIt()
        {
            var tugged = GameObject.Find("Tugged");
            var tugging = GameObject.Find("Tugger");
            Assert.IsNotNull(tugged, "the Physics2D scene has a Tugged box (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(tugging, "the Physics2D scene has a Tugger");
            var tugger = tugging.GetComponent<Tugger2D>();
            var required = typeof(Tugger2D).GetCustomAttributes(typeof(RequireComponent), true).Cast<RequireComponent>().Select(r => r.m_Type0).ToList();
            CollectionAssert.DoesNotContain(required, typeof(PurrRigidbody2D), "another object's PurrRigidbody2D asks for none on the Tugger");
            Assert.IsNull(tugging.GetComponent<PurrRigidbody2D>());
            yield return Until(() => Shown(tugging) && Shown(tugged), 30, "the match to show the tugger and the box");
            yield return Until(() => tugger.damping != 0, 10, "the tugger's code to read the box through its reference");
            // A frame shows a float field blended between two ticks: from two ticks after the first that read it, both
            // ticks of the blend hold the damping
            var read = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= read + 2, 10, "two ticks after the first read");
            Assert.AreEqual(0.25f, tugger.damping, 1e-6f, "the Tugged box's angular damping, read through Tugger2D.target");
            Assert.AreEqual(0f, tugger.velocity.magnitude, 1e-6f, "the box floats where it is: its Rigidbody2D has no gravity");
            var from = tugged.transform.position;
            Assert.IsTrue(runner.SendCommand("Yard2D.Tugger2D_Tug", IdOf(tugging), new object[] { new Vector2(-3, 0) }));
            yield return Until(() => tugger.tugs == 1, 10, "the tugger's code to give the pull");
            var pulled = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= pulled + 2, 10, "two ticks after the pull");
            Assert.AreEqual(-1.5f, tugger.velocity.x, 1e-4f, "3 at once over 2 kilograms, read through the reference");
            Assert.AreEqual(0f, tugger.velocity.y, 1e-4f, "no gravity");
            yield return Until(() => tugged.transform.position.x < from.x - 1, 10, "the box to go a meter along -x");
            Assert.AreEqual(from.y, tugged.transform.position.y, 1e-3f, "the box goes along x alone");
            Assert.AreEqual(-22f, tugging.transform.position.x, 1e-6f, "the tugger stays where it is");
        }

        // A plain script's Physics2D.Raycast hits the ball where the simulation has it, falling and at rest: the mirror,
        // WhenAsked, keeps its collider there, with nothing else that would sync it (no step of Unity's)
        [UnityTest]
        public IEnumerator APlainRaycastHitsTheBallWhereTheSimulationHasIt()
        {
            yield return StartWith(PhysicsMirror.WhenAsked, false);
            Assert.AreEqual(SimulationMode2D.Script, Physics2D.simulationMode, "nothing steps Unity's 2D physics: the test stopped it");
            var collider = ball.GetComponent<CircleCollider2D>();
            yield return Until(() => ball.transform.position.y < 8, 20, "the ball to fall below 8 m");
            for (var i = 0; i < 2; i++)
            {
                var hit = Physics2D.Raycast(new Vector2(0, 50), Vector2.down, 100);
                Assert.IsNotNull(hit.collider, "the ray down hits something");
                Assert.AreSame(collider, hit.collider, "the ray down hits the ball first");
                Assert.AreEqual(ball.transform.position.y + 0.5f, hit.point.y, 1e-3f, "the ray hits the ball's top, where the frame shows it");
                if (i == 0) yield return Resting(ball, 20, "the ball");
            }
            // Beside the ball the ray goes on to the floor, which the simulation has as scenery
            var beside = Physics2D.Raycast(new Vector2(3, 50), Vector2.down, 100);
            Assert.AreSame(floor.GetComponent<BoxCollider2D>(), beside.collider);
            Assert.AreEqual(0f, beside.point.y, 1e-4f);
        }

        // The game's own code asks Unity's Physics2D in a [Simulate] method (Looker2D), and the simulation's 2D physics
        // answers as Unity's own does: each query asked again here of Unity's Physics2D, which has the same static
        // colliders where the simulation has them (scenery, both physics', mirrored or not), gives what the Looker2D kept. The ledge is on
        // Ledge, which the project's Physics 2D matrix keeps from Default, and the gate is a trigger, which every query
        // meets with the project's Queries Hit Triggers on, as a ray that starts in a collider meets it there with
        // Queries Start In Colliders on. Each pair is logged; a cast is held to a centimeter, as Box2D's stop short of a
        // face or past it by their slop, and Unity's Box2D gives a box a skin of its Default Contact Offset
        [UnityTest]
        public IEnumerator TheGamesQueriesAnswerAsUnitysOwnPhysics2DDoes()
        {
            var looking = GameObject.Find("Looker2D");
            Assert.IsNotNull(looking, "the Physics2D scene has a Looker2D (Assets/Editor/Setup.cs)");
            var looker = looking.GetComponent<Looker2D>();
            yield return Until(() => Shown(looking), 30, "the match to show the looker");
            var shown = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= shown + 3, 10, "three ticks after the looker shows");
            Assert.IsTrue(Physics2D.queriesHitTriggers && Physics2D.queriesStartInColliders, "the project's queries settings are Unity's defaults");
            var said = new System.Text.StringBuilder("[queries2d] the simulation's, then Unity's own:");
            void Same(string what, float simulation, float unity, float within)
            {
                said.Append($"\n  {what}: {simulation:R} {unity:R}");
                Assert.AreEqual(unity, simulation, within, what);
            }
            void Same2(string what, Vector2 simulation, Vector2 unity, float within)
            {
                Same(what + ".x", simulation.x, unity.x, within);
                Same(what + ".y", simulation.y, unity.y, within);
            }
            Vector2 at = looking.transform.position;
            Assert.AreEqual(new Vector2(40, 6), at);

            // A ray down: the ledge, which Unity's default layers have, then the shelf past it with Default's alone
            var hit = Physics2D.Raycast(at, Vector2.down, 10f);
            Assert.IsTrue(hit && looker.down, "both rays down meet the ledge");
            Same("down.distance", looker.downDistance, hit.distance, 1e-4f);
            Same("down.fraction", looker.downFraction, hit.fraction, 1e-5f);
            Same2("down.point", looker.downPoint, hit.point, 1e-4f);
            Same2("down.normal", looker.downNormal, hit.normal, 1e-5f);
            Same2("down.centroid", looker.downCentroid, hit.centroid, 1e-4f);
            Same2("down.transform", looker.downAt, hit.transform.position, 1e-4f);
            Assert.AreEqual(hit.collider.gameObject.layer, looker.downLayer, "the layer of what the ray met");
            Same("pastLedge", looker.pastLedge, Physics2D.Raycast(at, Vector2.down, 10f, 1).distance, 1e-4f);
            Same("ledgeOnly", looker.ledgeOnly, Physics2D.Raycast(at, Vector2.down, 10f, LayerMask.GetMask("Ledge")).distance, 1e-4f);
            // A ray that starts in the ledge
            var start = Physics2D.Raycast(new Vector2(40, 2), Vector2.right, 3f);
            Assert.IsTrue(start && looker.inside, "both rays that start in the ledge meet it");
            Same("inside.fraction", looker.insideFraction, start.fraction, 1e-5f);
            Same2("inside.point", looker.insidePoint, start.point, 1e-4f);
            Same2("inside.normal", looker.insideNormal, start.normal, 1e-5f);

            // Shapes cast toward the gate
            var round = Physics2D.CircleCast(at, 0.5f, Vector2.right, 10f);
            Same("circle", looker.circle, round.distance, 0.01f);
            Same2("circle.centroid", looker.circleCentroid, round.centroid, 0.01f);
            Same2("circle.normal", looker.circleNormal, round.normal, 1e-3f);
            // ...its point the middle of the circle's outline and the gate's with Unity's skin of 0.01 (5 mm out without)
            Same2("circle.point", looker.circlePoint, round.point, 1e-3f);
            var square = Physics2D.BoxCast(at, new Vector2(1, 1), 0, Vector2.right, 10f);
            Same("box", looker.box, square.distance, 0.01f);
            // ...the middle of where the faces meet, as Unity's (Box2D's own is elsewhere on the face)
            Same2("box.point", looker.boxPoint, square.point, 1e-3f);
            // A box cast down onto the shelf's end, half over it: the middle of where they're across, 41.3 to 42, 1 cm
            // from Unity's, which its Box2D clips to the box's sides less the two skins
            var edge = Physics2D.BoxCast(new Vector2(41.8f, 3), new Vector2(1, 1), 0, Vector2.down, 10f);
            Same("edge.point.x", looker.edgePoint.x, edge.point.x, 0.011f);
            Same("edge.point.y", looker.edgePoint.y, edge.point.y, 1e-3f);
            Same("turned", looker.turned, Physics2D.BoxCast(at, new Vector2(1, 1), 45, Vector2.right, 10f).distance, 0.01f);
            Same("standing", looker.standing, Physics2D.CapsuleCast(at, new Vector2(1, 2), CapsuleDirection2D.Vertical, 0, Vector2.right, 10f).distance, 0.01f);
            Same("lying", looker.lying, Physics2D.CapsuleCast(at, new Vector2(2, 1), CapsuleDirection2D.Horizontal, 0, Vector2.right, 10f).distance, 0.01f);
            Assert.AreEqual(Physics2D.CircleCastAll(at, 0.25f, Vector2.right, 10f).Length, looker.sweptAll, "a thin circle's All: the gate and the wall");

            // Overlaps
            Assert.AreEqual(Physics2D.OverlapCircleAll(new Vector2(40, 1), 1f).Length, looker.around, "a circle between the shelf and the ledge");
            Assert.AreEqual(Physics2D.OverlapCircleAll(new Vector2(40, 1), 1f, 1).Length, looker.aroundShelf, "...of Default alone");
            Assert.AreEqual(Physics2D.OverlapAreaAll(new Vector2(39, 0), new Vector2(41, 3)).Length, looker.area, "an area over both");
            Assert.AreEqual(Physics2D.OverlapBoxAll(new Vector2(40, 0), new Vector2(1, 1), 30).Length, looker.turnedBox, "a turned box in the shelf");
            Assert.AreEqual(Physics2D.OverlapCapsuleAll(new Vector2(48, 6), new Vector2(0.5f, 1), CapsuleDirection2D.Vertical, 0).Length, looker.capsule, "a capsule in the wall");
            Assert.AreEqual(Physics2D.OverlapPoint(new Vector2(44, 6)) != null, looker.atGate, "a point in the gate");
            Assert.AreEqual(Physics2D.OverlapPoint(new Vector2(40, 4)) == null, looker.atNothing, "a point in nothing");

            // Layers
            Assert.AreEqual(LayerMask.NameToLayer("Ledge"), looker.ledgeLayer);
            Assert.AreEqual(looking.layer, looker.mine);
            Assert.AreEqual(Physics2D.GetIgnoreLayerCollision(0, looker.ledgeLayer), looker.passes, "Default and Ledge pass each other by");
            Assert.AreEqual(Physics2D.GetLayerCollisionMask(8), looker.ledgeRow, "Ledge's row of the matrix");
            Debug.Log(said.ToString());
        }

        // The ball falls through the coin's trigger (a static sensor in the simulation), whose OnTriggerEnter2D and
        // OnTriggerExit2D, marked, the simulation sends once each, handed the ball's collider; Unity finds neither on the
        // coin to call (the post-processor renamed both)
        [UnityTest]
        public IEnumerator TheSimulationSendsTheCoinItsTrigger2D()
        {
            var coined = GameObject.Find("Coin2D");
            Assert.IsNotNull(coined, "the Physics2D scene has a Coin2D (Assets/Editor/Setup.cs)");
            var coin = coined.GetComponent<Coin2D>();
            const System.Reflection.BindingFlags any = System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.Static
                | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic;
            Assert.IsNull(typeof(Coin2D).GetMethod("OnTriggerEnter2D", any), "Unity finds no OnTriggerEnter2D on the coin to call");
            Assert.IsNull(typeof(Coin2D).GetMethod("OnTriggerExit2D", any), "...nor OnTriggerExit2D");
            yield return Until(() => Shown(coined), 30, "the match to show the coin");
            yield return Resting(ball, 20, "the ball");
            var rested = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= rested + 2, 10, "two ticks after the ball rests");
            Debug.Log($"[messages2d] the coin: picked {coin.picked}, left {coin.left}, the ball at {coin.pickedAt:F4} as it came in");
            Assert.AreEqual(1, coin.picked, "the ball came into the coin once");
            Assert.AreEqual(1, coin.left, "...and left it once");
            Assert.AreEqual(0f, coin.pickedAt.x, 1e-3f, "handed the ball's collider: where the ball was");
            Assert.That(coin.pickedAt.y, Is.InRange(5f, 6.5f), "...as it came into the coin, whose top is 5.5 meters up");
        }

        // Unity's own 2D physics, on the ball UnityOnlyPhysics keeps Unity's (Landing2D, plain C#): what it hands that
        // ball's OnCollisionEnter2D as it lands on the floor is what the simulation hands the simulated ball's marked one
        // (Lander2D), each after a fall of 9.5 meters by the project's gravity of 12, so about 15.1 meters a second. The
        // floor comes at the ball (relativeVelocity is up: the other's velocity less this one's), a contact's normal
        // points from the floor to the ball, and a circle on a box touches at one point. The simulation's is the two
        // bodies' velocities as the tick began, within a tick's gravity (0.3 meters a second) of Unity's
        [UnityTest]
        public IEnumerator UnitysOwnCollision2DIsWhatTheSimulationHands()
        {
            var lander = ball.GetComponent<Lander2D>();
            var landing = unityBall.GetComponent<Landing2D>();
            Assert.IsNotNull(lander, "the ball has a Lander2D (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(landing, "Unity's ball has a Landing2D");
            yield return Resting(ball, 20, "the ball");
            yield return Resting(unityBall, 20, "Unity's ball");
            var rested = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= rested + 2, 10, "two ticks after the ball rests");
            Debug.Log($"[messages2d] the ball landed: the simulation's relativeVelocity {lander.relativeVelocity:F4}, normal {lander.normal:F4}, {lander.contacts} contacts; " +
                      $"Unity's own {landing.relativeVelocity:F4}, normal {landing.normal:F4}, {landing.contacts} contacts");
            Assert.AreEqual(1, lander.landings, "the simulation sent the ball OnCollisionEnter2D once");
            Assert.GreaterOrEqual(landing.landings, 1, "Unity sent its ball OnCollisionEnter2D");
            Assert.Greater(landing.relativeVelocity.y, 10f, "the floor comes up at Unity's ball");
            Assert.AreEqual(0f, landing.relativeVelocity.x, 0.1f);
            Assert.AreEqual(landing.relativeVelocity.y, lander.relativeVelocity.y, 0.6f, "the floor comes at the simulation's ball as fast");
            Assert.AreEqual(0f, lander.relativeVelocity.x, 0.1f);
            Assert.AreEqual(1f, landing.normal.y, 1e-3f, "Unity's normal points from the floor to the ball");
            Assert.AreEqual(landing.normal.x, lander.normal.x, 1e-3f, "the simulation's normal is Unity's");
            Assert.AreEqual(landing.normal.y, lander.normal.y, 1e-3f);
            Assert.AreEqual(landing.contacts, lander.contacts, "as many contacts");
        }

        // A ball of a bouncy PhysicsMaterial2D (Bounciness 0.8, which the bake wrote as its shape's bounce, and the
        // floor's none: the larger is the pair's, as Unity's Maximum has it) dropped 5.5 meters onto a floor bounces back
        // up, to 0.8 squared of what it fell (3.52 meters) above where it rests, as Unity's own beside it does. Unity's
        // bounces a little higher: Box2D 2.x lets a ball sink into the floor for up to a step before it pushes it out, and
        // it bounces by the speed it had there (0.25 higher at most here); Box2D 3 meets it at the floor. With the
        // material unread it wouldn't bounce at all, the bounce threshold being 2 meters a second
        [UnityTest]
        public IEnumerator TheBouncyBallBouncesAsUnitysOwnDoes()
        {
            var items = new[] { GameObject.Find("Bouncy"), GameObject.Find("UnityBouncy") };
            Assert.IsNotNull(items[0], "the Physics2D scene has a Bouncy ball (Assets/Editor/Setup.cs)");
            Assert.AreEqual(0.8f, items[1].GetComponent<CircleCollider2D>().sharedMaterial.bounciness, "Unity's twin is as bouncy");
            yield return Until(() => Shown(items[0]), 30, "the match to show the bouncy ball");
            // Each one's lowest, then once it's on its way up again its highest, until it falls from there
            var lowest = new[] { float.MaxValue, float.MaxValue };
            var highest = new[] { float.MinValue, float.MinValue };
            var done = new bool[2];
            var started = Time.realtimeSinceStartup;
            while (!done[0] || !done[1])
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"Waited 20 seconds for the bouncy balls to bounce; they're at {items[0].transform.position} and {items[1].transform.position}");
                yield return null;
                for (var i = 0; i < 2; i++)
                {
                    var y = items[i].transform.position.y;
                    if (highest[i] == float.MinValue)
                    {
                        lowest[i] = Mathf.Min(lowest[i], y);
                        if (lowest[i] < 1.5f && y > lowest[i] + 0.05f) highest[i] = y;
                        continue;
                    }
                    if (y > highest[i]) highest[i] = y;
                    else if (y < highest[i] - 0.2f) done[i] = true;
                }
            }
            Debug.Log($"[measured] the bouncy balls, Unity {Application.unityVersion}: the simulation's bounces to {highest[0]:F4}, Unity's own to {highest[1]:F4}");
            var ideal = 0.5f + 0.8f * 0.8f * 5.5f;
            Assert.AreEqual(ideal, highest[0], 0.1f, "the simulation's ball bounces up again by 0.8: its shape has the material's bounce");
            Assert.Greater(highest[1], ideal - 0.1f, "Unity's own ball bounces up again");
            Assert.AreEqual(highest[1], highest[0], 0.3f, "the two bounce as high, within what Unity's sinking adds");
        }

        // Polygons hold things as Unity's own do: a block (a PolygonCollider2D, a square a meter wide) falls into a cup
        // (a static PolygonCollider2D shaped as a U, which the bake cut into convex pieces) and rests on its floor inside,
        // a meter up, its center 1.5 up; a ball (0.8 across, its CircleCollider2D scaled) in a frame's hole (a path inside
        // another) falls onto the hole's bottom, a meter up the frame, its center 1.4 up it. Each rests where Unity's own
        // twin does, within what their skins make of it (Unity's Box2D gives a polygon a skin of a centimeter, Physics
        // 2D's Default Contact Offset). Were the cup one convex shape the block would rest on its top, 3 up, and were the
        // hole filled the ball would be thrown out of it
        [UnityTest]
        public IEnumerator PolygonsHoldWhatUnitysOwnDo()
        {
            var block = GameObject.Find("CupBlock");
            var held = GameObject.Find("FrameBall");
            Assert.IsNotNull(block, "the Physics2D scene has a CupBlock (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(held, "...and a FrameBall");
            var unityBlock = GameObject.Find("UnityCupBlock");
            var unityHeld = GameObject.Find("UnityFrameBall");
            yield return Until(() => Shown(block) && Shown(held), 30, "the match to show the block and the frame's ball");
            foreach (var (item, what) in new[] { (block, "the block"), (unityBlock, "Unity's block"), (held, "the frame's ball"), (unityHeld, "Unity's frame's ball") })
            {
                yield return Resting(item, 20, what);
            }
            var cup = GameObject.Find("Cup").transform.position;
            var frame = GameObject.Find("Frame").transform.position;
            Debug.Log($"[measured] polygons, Unity {Application.unityVersion}: the block rests {block.transform.position.y - cup.y:F4} up the cup, Unity's own {unityBlock.transform.position.y - GameObject.Find("UnityCup").transform.position.y:F4}; " +
                      $"the ball {held.transform.position.y - frame.y:F4} up the frame, Unity's own {unityHeld.transform.position.y - GameObject.Find("UnityFrame").transform.position.y:F4}");
            Assert.AreEqual(cup.y + 1.5f, block.transform.position.y, 0.02f, "the block rests on the cup's floor inside");
            Assert.AreEqual(cup.x + 2, block.transform.position.x, 0.01f, "...between its walls");
            Assert.AreEqual(0f, Mathf.DeltaAngle(0, block.transform.eulerAngles.z), 0.5f, "...flat");
            Assert.AreEqual(unityBlock.transform.position.y - GameObject.Find("UnityCup").transform.position.y, block.transform.position.y - cup.y, 0.03f, "as Unity's own block does");
            Assert.AreEqual(frame.y + 1.4f, held.transform.position.y, 0.02f, "the ball rests on the bottom of the frame's hole");
            Assert.AreEqual(frame.x + 2, held.transform.position.x, 0.01f);
            Assert.AreEqual(unityHeld.transform.position.y - GameObject.Find("UnityFrame").transform.position.y, held.transform.position.y - frame.y, 0.03f, "as Unity's own ball does");
        }

        static readonly Vector2 DownTheSlope = new Vector2(Mathf.Cos(30 * Mathf.Deg2Rad), -Mathf.Sin(30 * Mathf.Deg2Rad));

        // A crate on a slope of an EdgeCollider2D falling 30 degrees (the bake's segments) slides down it at
        // g (sin 30 - f cos 30), as Unity's own crate on Unity's own slope beside it does. The crate's material has a
        // Friction of 0.1 and the slope none (Unity's default, 0.4), and f is the two mixed: Box2D's square root of their
        // product, 0.2, which is Unity 6's default Friction Combine, Mean, if Unity's crate slides as fast (3.92 a second
        // each second; an Average, 0.25, would be 3.40, and the crate's own 0.1 4.96)
        [UnityTest]
        public IEnumerator ACrateSlidesDownTheEdgeAsUnitysOwnDoes()
        {
            var slid = GameObject.Find("SlopeCrate");
            var unitySlid = GameObject.Find("UnitySlopeCrate");
            Assert.IsNotNull(slid, "the Physics2D scene has a SlopeCrate (Assets/Editor/Setup.cs)");
            yield return Until(() => Shown(slid), 30, "the match to show the crate on the slope");
            var starts = new Dictionary<GameObject, Vector2> { [slid] = slid.transform.position, [unitySlid] = unitySlid.transform.position };
            double Down(GameObject o) => Vector2.Dot((Vector2)o.transform.position - starts[o], DownTheSlope);
            var a = new double[2];
            Assert.AreEqual(0.1f, unitySlid.GetComponent<BoxCollider2D>().sharedMaterial.friction, "Unity's crate is as slippery");
            yield return Accelerations(slid, unitySlid, Down, 0.1, 3, () => Down(slid) >= 3 && Down(unitySlid) >= 3, 20, "the crate's slide down the edge", a);
            var expected = Gravity * (Mathf.Sin(30 * Mathf.Deg2Rad) - Math.Sqrt(0.1 * 0.4) * Mathf.Cos(30 * Mathf.Deg2Rad));
            Assert.AreEqual(expected, a[0], 0.05, "the simulation's crate slides down the edge by friction 0.1 and 0.4 mixed, 0.2");
            Assert.AreEqual(expected, a[1], 0.05, "Unity's own crate does: Unity's Mean is Box2D's mixing");
            Assert.AreEqual(a[1], a[0], 0.05, "the two slide alike");
            foreach (var (item, who) in new[] { (slid, "the simulation's crate"), (unitySlid, "Unity's crate") })
            {
                Assert.AreEqual(-30f, Mathf.DeltaAngle(0, item.transform.eulerAngles.z), 0.5f, $"{who} slides turned as the slope is");
            }
        }

        // A crate whose own code turns its Collider2D off (Dropper2D: `GetComponent<Collider2D>().enabled = false`) drops
        // through its platform, and turned on again a second later lands on the floor 10 meters under it, where Unity's
        // own twin, turned off and on in plain C# (Dropping2D), lands beside it. While it's off the mirror, WhenAsked,
        // has Unity's collider off too, and a plain OverlapPoint misses it as the simulation's queries do; on again, it
        // finds it
        [UnityTest]
        public IEnumerator ACrateDropsThroughItsPlatformAsUnitysOwnDoes()
        {
            yield return StartWith(PhysicsMirror.WhenAsked, true);
            var dropping = GameObject.Find("Dropper");
            var unityDropping = GameObject.Find("UnityDropper");
            Assert.IsNotNull(dropping, "the Physics2D scene has a Dropper (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(unityDropping, "...and a UnityDropper");
            yield return Until(() => Shown(dropping), 30, "the match to show the Dropper");
            var dropper = dropping.GetComponent<Dropper2D>();
            var collider = dropping.GetComponent<BoxCollider2D>();
            yield return Until(() => dropper.ticks > 2, 20, "the Dropper's first ticks");
            Assert.IsTrue(dropper.on, "the crate's collider reads on before it's turned off");
            Assert.IsTrue(collider.enabled, "...and Unity's is on");
            yield return Until(() => dropper.ticks > dropper.offAt, 20, "the Dropper to turn its collider off");
            Assert.IsFalse(dropper.on, "`enabled` reads off the tick after it's turned off");
            Assert.IsFalse(collider.enabled, "the mirror has Unity's collider off while the simulation's is");
            CollectionAssert.DoesNotContain(Physics2D.OverlapPointAll(dropping.transform.position), collider, "a plain query misses it");
            yield return Until(() => dropper.ticks > dropper.onAt, 20, "the Dropper to turn its collider on again");
            Assert.IsTrue(dropper.on, "`enabled` reads on again");
            Assert.IsTrue(collider.enabled, "the mirror has Unity's collider on again");
            Assert.Less(dropping.transform.position.y, -1.5f, "the crate fell through the platform while it was off");
            Assert.AreSame(collider, Physics2D.OverlapPoint(dropping.transform.position), "a plain query finds it again");
            yield return Resting(dropping, 20, "the Dropper");
            yield return Resting(unityDropping, 20, "Unity's Dropper");
            var floorTop = GameObject.Find("DropFloor").transform.position.y + 0.5f;
            var unityFloorTop = GameObject.Find("UnityDropFloor").transform.position.y + 0.5f;
            Debug.Log($"[measured] a collider turned off and on, Unity {Application.unityVersion}: the crate rests {dropping.transform.position.y - floorTop:F4} over its floor, Unity's own {unityDropping.transform.position.y - unityFloorTop:F4}");
            Assert.AreEqual(floorTop + 0.5f, dropping.transform.position.y, 0.02f, "the crate rests on the floor under the platform");
            Assert.AreEqual(GameObject.Find("DropFloor").transform.position.x, dropping.transform.position.x, 0.01f, "...under where it stood");
            Assert.AreEqual(unityDropping.transform.position.y - unityFloorTop, dropping.transform.position.y - floorTop, 0.03f, "as Unity's own crate does");
            Assert.AreEqual(unityDropping.transform.position.x - GameObject.Find("UnityDropFloor").transform.position.x,
                dropping.transform.position.x - GameObject.Find("DropFloor").transform.position.x, 0.01f, "...under where it stood, as Unity's own");
        }

        // A crate sent up through a one-way platform (a PlatformEffector2D, its collider Used By Effector) lands on it, and
        // one sent left at a wall one-way to its left (Rotational Offset 90) goes through it, as Unity's own crates do
        // (the Box2D package's OneWay, which purr bakes the effector into)
        [UnityTest]
        public IEnumerator ACrateJumpsUpThroughAOneWayPlatformAsUnitysOwnDoes()
        {
            var jumping = GameObject.Find("Jumper");
            var unityJumping = GameObject.Find("UnityJumper");
            var walking = GameObject.Find("Walker");
            var unityWalking = GameObject.Find("UnityWalker");
            Assert.IsNotNull(jumping, "the Physics2D scene has a Jumper (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(unityJumping, "...and a UnityJumper");
            yield return Until(() => Shown(jumping) && Shown(walking), 30, "the match to show the Jumper and the Walker");
            var jumper = jumping.GetComponent<Jumper2D>();
            var unityJumper = unityJumping.GetComponent<Jumping2D>();
            // Up 4.2 meters and down again onto the platform: about 45 ticks
            yield return Until(() => jumper.ticks > jumper.jumpAt + 60, 20, "the Jumper's jump");
            yield return Until(() => unityJumper.steps > unityJumper.jumpAt + 60, 20, "Unity's Jumper's jump");
            yield return Resting(jumping, 20, "the Jumper");
            yield return Resting(unityJumping, 20, "Unity's Jumper");
            yield return Resting(walking, 20, "the Walker");
            yield return Resting(unityWalking, 20, "Unity's Walker");
            var platform = GameObject.Find("JumpPlatform").transform.position;
            var unityPlatform = GameObject.Find("UnityJumpPlatform").transform.position;
            float top = platform.y + 0.25f, unityTop = unityPlatform.y + 0.25f;
            var wall = GameObject.Find("JumpWall").transform.position.x;
            var unityWall = GameObject.Find("UnityJumpWall").transform.position.x;
            Debug.Log($"[measured] a one-way platform, Unity {Application.unityVersion}: the crate rose to {jumper.highest - top:F4} over its top and rests {jumping.transform.position.y - top:F4} over it, Unity's own {unityJumper.highest - unityTop:F4} and {unityJumping.transform.position.y - unityTop:F4}; the crate sent through the wall stops {walking.transform.position.x - wall:F4} from it, Unity's own {unityWalking.transform.position.x - unityWall:F4}");
            Assert.Greater(jumper.highest, top + 0.5f, "the crate rose through the platform, past its top");
            Assert.AreEqual(top + 0.5f, jumping.transform.position.y, 0.02f, "...and stands on it");
            Assert.AreEqual(platform.x, jumping.transform.position.x, 0.01f, "...where it rose");
            Assert.AreEqual(unityJumping.transform.position.y - unityTop, jumping.transform.position.y - top, 0.03f, "as Unity's own crate does");
            Assert.AreEqual(unityJumper.highest - unityTop, jumper.highest - top, 0.1f, "...and as high");
            Assert.Less(walking.transform.position.x, wall - 1, "the crate went left through the wall, which is one-way to its left");
            Assert.AreEqual(unityWalking.transform.position.x - unityWall, walking.transform.position.x - wall, 0.1f, "as Unity's own crate does");
        }

        // Joints: each rig of Assets/Editor/Setup.cs, about (400, 0), beside its twin about
        // (460, 0), which UnityOnlyPhysics keeps Unity's own. purr baked each joint into the Box2D package's, the joint's
        // own body its first and what it's connected to, or the world, its second; where the two come to rest or keep a
        // pace, the simulation's is where Unity's own is: a limit, a motor or a slide the other way round, or a spring
        // of another stiffness, would part them

        const float Joints = 400, UnityJoints = 460;

        // A rig and its twin, as the scene has them
        static (GameObject simulated, GameObject own) Twins(string name)
        {
            var simulated = GameObject.Find(name);
            var own = GameObject.Find("Unity" + name);
            Assert.IsNotNull(simulated, $"the Physics2D scene has a {name} (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(own, $"...and its twin Unity{name}");
            Assert.IsNull(own.GetComponent<PurrEntity>(), $"Unity{name} is Unity's own");
            return (simulated, own);
        }

        // How far an object has turned about z, counterclockwise, in degrees from -180 to 180
        static float Turned(GameObject item) => Mathf.DeltaAngle(0, item.transform.eulerAngles.z);

        // How fast the simulation's `item` turns, in degrees a second, over `seconds` of the match's ticks and six frames
        // at least: what the frames show is fit against the tick and its blend, as Accelerations fits a place
        IEnumerator Turning(GameObject item, float seconds, double[] measured)
        {
            var fit = new Fit();
            var ticks = new HashSet<uint>();
            var last = item.transform.eulerAngles.z;
            double turned = 0;
            var first = runner.packet.Tick;
            var started = Time.realtimeSinceStartup;
            while (runner.packet.Tick - first < seconds / TickSeconds || ticks.Count < 6)
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"Waited 20 seconds for {seconds} seconds of {item.name}'s turn; the match is at tick {runner.packet.Tick}, from {first}");
                yield return null;
                var z = item.transform.eulerAngles.z;
                turned += Mathf.DeltaAngle(last, z);
                last = z;
                double a = runner.packet.Alpha;
                var s = runner.packet.Tick - 1 + a;
                fit.Add(1, s, s * s + a * (1 - a), turned);
                ticks.Add(runner.packet.Tick);
            }
            Assert.GreaterOrEqual(ticks.Count, 6, $"{item.name} was seen at six ticks at least");
            measured[0] = fit.Solve()[1] / TickSeconds;
        }

        // A bar hinged to the world at its left end swings down through the bottom, its end held at the hinge; the same
        // bar, its hinge's limits -10 to 30 degrees, falls to the limit Unity's falls to and rests on it; and a disc on a
        // hinge at its middle whose motor goes 90 degrees a second turns at that pace the way Unity's does
        [UnityTest]
        public IEnumerator HingesHoldAndTurnAsUnitysOwnDo()
        {
            var (swing, ownSwing) = Twins("Swing");
            var (limited, ownLimited) = Twins("Limited");
            var (spinner, ownSpinner) = Twins("Spinner");
            yield return Until(() => Shown(swing) && Shown(limited) && Shown(spinner), 30, "the match to show the hinged bars and the spinner");
            // Each bar until its middle goes under the hinge from one side to the other between two frames: through the
            // bottom, a meter under the hinge, as the hinge holds its end. It swings on (nothing damps it), and so is
            // watched from wherever it is, the match's and Unity's apart: Unity's started as the scene loaded and the
            // match's as the match did, frames before the match showed it. A frame is a third of a second at most, a
            // swing there and back more than two
            var held = new float[2];
            var lowest = new[] { 8f, 8f };
            var through = new bool[2];
            var side = new float[2];
            var started = Time.realtimeSinceStartup;
            while (!through[0] || !through[1])
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"Waited 20 seconds for the bars to swing through the bottom; they're at {swing.transform.position} and {ownSwing.transform.position}");
                yield return null;
                for (var i = 0; i < 2; i++)
                {
                    var bar = (i == 0 ? swing : ownSwing).transform;
                    var pivot = new Vector2(i == 0 ? Joints : UnityJoints, 8);
                    held[i] = Mathf.Max(held[i], Vector2.Distance(bar.TransformPoint(-1, 0, 0), pivot));
                    lowest[i] = Mathf.Min(lowest[i], bar.position.y);
                    var now = Mathf.Sign(bar.position.x - pivot.x);
                    through[i] |= side[i] != 0 && now != side[i];
                    side[i] = now;
                }
            }
            var spun = new double[1];
            yield return Turning(spinner, 1, spun);
            var ownSpun = ownSpinner.GetComponent<Rigidbody2D>().angularVelocity;
            foreach (var item in new[] { limited, ownLimited }) yield return Resting(item, 20, item.name);
            Debug.Log($"[measured] hinges, Unity {Application.unityVersion}: the swinging bar's end held {held[0]:F4} of its hinge at most and its middle down to {lowest[0]:F4}, Unity's {held[1]:F4} and {lowest[1]:F4}; " +
                      $"the limited bar rests at {Turned(limited):F3} degrees, Unity's at {Turned(ownLimited):F3}; the spinner turns {spun[0]:F3} degrees a second, Unity's {ownSpun:F3}");
            Assert.Less(held[0], 0.02f, "the hinge holds the bar's end where it was");
            Assert.Less(held[1], 0.02f, "...as Unity's does");
            Assert.AreEqual(Turned(ownLimited), Turned(limited), 1f, "the limited bar rests on the limit Unity's rests on");
            Assert.AreEqual(ownSpun, spun[0], 1, "the spinner turns as fast as Unity's, the same way round");
            Assert.AreEqual(90, Math.Abs(spun[0]), 1, "...at its motor's 90 degrees a second");
            Assert.Less(Vector2.Distance(new Vector2(Joints + 9, 8), spinner.transform.position), 1e-3f, "...where it is");
        }

        // A ball on a DistanceJoint2D of 2 swings down on it, as far from where it's held throughout; a ball on one of 3,
        // Max Distance Only, falls the 2 meters it's slack and hangs; and a box a meter under a SpringJoint2D of 1, 2
        // hertz, sinks by its weight over the spring's stiffness, its mass times (2 pi 2) squared: each as Unity's does
        [UnityTest]
        public IEnumerator DistanceAndSpringJointsHoldAsUnitysOwnDo()
        {
            var (pendulum, ownPendulum) = Twins("Pendulum");
            var (roped, ownRoped) = Twins("Roped");
            var (sprung, ownSprung) = Twins("Sprung");
            yield return Until(() => Shown(pendulum) && Shown(roped) && Shown(sprung), 30, "the match to show the pendulum, the roped ball and the sprung box");
            // Each ball until it goes under where it's held from one side to the other between two frames: through the
            // bottom, 2 meters under there, as the joint holds it 2 meters off. As the hinged bar's (HingesHoldAndTurn),
            // it swings on, and is watched from wherever it is
            var off = new float[2];
            var lowest = new[] { 8f, 8f };
            var through = new bool[2];
            var side = new float[2];
            var started = Time.realtimeSinceStartup;
            while (!through[0] || !through[1])
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"Waited 20 seconds for the pendulums to swing through the bottom; they're at {pendulum.transform.position} and {ownPendulum.transform.position}");
                yield return null;
                for (var i = 0; i < 2; i++)
                {
                    var at = (Vector2)(i == 0 ? pendulum : ownPendulum).transform.position;
                    var held = new Vector2((i == 0 ? Joints : UnityJoints) + 12, 8);
                    off[i] = Mathf.Max(off[i], Mathf.Abs(Vector2.Distance(at, held) - 2));
                    lowest[i] = Mathf.Min(lowest[i], at.y);
                    var now = Mathf.Sign(at.x - held.x);
                    through[i] |= side[i] != 0 && now != side[i];
                    side[i] = now;
                }
            }
            foreach (var item in new[] { roped, ownRoped, sprung, ownSprung }) yield return Resting(item, 20, item.name);
            Debug.Log($"[measured] distance joints, Unity {Application.unityVersion}: the pendulum off its length {off[0]:F4} at most, down to {lowest[0]:F4}, Unity's {off[1]:F4} and {lowest[1]:F4}; " +
                      $"the roped ball hangs at {roped.transform.position.y:F4}, Unity's at {ownRoped.transform.position.y:F4}; the sprung box at {sprung.transform.position.y:F4}, Unity's at {ownSprung.transform.position.y:F4}");
            Assert.Less(off[0], 0.02f, "the joint holds the ball 2 meters from where it's held");
            Assert.Less(off[1], 0.02f, "...as Unity's does");
            Assert.AreEqual(5f, roped.transform.position.y, 0.02f, "the roped ball falls its slack and hangs 3 meters under where it's held");
            Assert.AreEqual(ownRoped.transform.position.y, roped.transform.position.y, 0.02f, "...as Unity's does");
            var sag = Gravity / Mathf.Pow(2 * Mathf.PI * 2, 2);
            Assert.AreEqual(7 - sag, sprung.transform.position.y, 0.01f, "the spring stretches by the box's weight over its stiffness");
            Assert.AreEqual(ownSprung.transform.position.y, sprung.transform.position.y, 0.01f, "...as Unity's does");
        }

        // Two boxes of a FixedJoint2D fall onto a floor as one, 1.5 meters apart throughout; a box on a SliderJoint2D
        // to the world along 60 degrees, limited to -2 to 0, goes as far along it as Unity's; a disc an axle holds on a
        // WheelJoint2D sinks on its suspension and its motor turns it as Unity's; a box held by a FrictionJoint2D of 5
        // newtons falls at 12 - 5 a second each second; and a box of a FixedJoint2D of 2 hertz to the world at its left
        // edge turns down about it as far as Unity's, its edge held: Unity's Frequency softens the weld's turn alone
        // (Box2D 2's), so a box welded at its middle wouldn't sink at all
        [UnityTest]
        public IEnumerator FixedSliderWheelAndFrictionJointsHoldAsUnitysOwnDo()
        {
            var (first, own) = Twins("Welded");
            var (second, ownSecond) = Twins("WeldedTo");
            var (slid, ownSlid) = Twins("Slid");
            var (wheel, ownWheel) = Twins("Wheel");
            var (braked, ownBraked) = Twins("Braked");
            var (soft, ownSoft) = Twins("Soft");
            yield return Until(() => Shown(first) && Shown(second) && Shown(slid) && Shown(wheel) && Shown(braked) && Shown(soft), 30,
                "the match to show the welded boxes, the slid box, the wheel, the braked box and the soft one");
            var fallen = new double[2];
            var apart = 0f;
            yield return Accelerations(braked, ownBraked, o => o.transform.position.y, -10, 7.5,
                () =>
                {
                    apart = Mathf.Max(apart, Mathf.Abs(Vector2.Distance(first.transform.position, second.transform.position) - 1.5f));
                    return braked.transform.position.y < -10 && ownBraked.transform.position.y < -10;
                }, 20, "the braked box's fall", fallen);
            var spun = new double[1];
            yield return Turning(wheel, 1, spun);
            var ownSpun = ownWheel.GetComponent<Rigidbody2D>().angularVelocity;
            foreach (var item in new[] { first, own, second, ownSecond, slid, ownSlid, wheel, ownWheel, soft, ownSoft }) yield return Resting(item, 20, item.name);
            Vector2 From(GameObject item, float x, float y) => (Vector2)item.transform.position - new Vector2(x, y);
            Debug.Log($"[measured] joints, Unity {Application.unityVersion}: the welded boxes rest at {first.transform.position.ToString("F4")} and {second.transform.position.ToString("F4")}, off by {apart:F4} at most falling, Unity's at {own.transform.position.ToString("F4")} and {ownSecond.transform.position.ToString("F4")}; " +
                      $"the slid box moved {From(slid, Joints + 29, 8).ToString("F4")}, Unity's {From(ownSlid, UnityJoints + 29, 8).ToString("F4")}; " +
                      $"the wheel rests at {From(wheel, Joints + 33, 8).ToString("F4")} turning {spun[0]:F3} degrees a second, Unity's at {From(ownWheel, UnityJoints + 33, 8).ToString("F4")} turning {ownSpun:F3}; " +
                      $"the soft weld's box turned {Turned(soft):F3} degrees, moved {From(soft, Joints + 41, 8).ToString("F4")}, Unity's {Turned(ownSoft):F3} and {From(ownSoft, UnityJoints + 41, 8).ToString("F4")}");
            Assert.Less(apart, 0.01f, "the weld holds the boxes 1.5 meters apart as they fall");
            Assert.AreEqual(0.25f, first.transform.position.y, 0.01f, "they rest on the floor");
            Assert.AreEqual(first.transform.position.y, second.transform.position.y, 0.01f, "...level");
            Assert.AreEqual(1.5f, second.transform.position.x - first.transform.position.x, 0.01f, "...the second where it was of the first");
            Assert.AreEqual(ownSecond.transform.position.x - own.transform.position.x, second.transform.position.x - first.transform.position.x, 0.01f, "...as Unity's are");
            Assert.AreEqual(own.transform.position.y, first.transform.position.y, 0.03f, "...as high as Unity's, within its contact offset");
            Assert.Less(Vector2.Distance(From(ownSlid, UnityJoints + 29, 8), From(slid, Joints + 29, 8)), 0.02f, "the slid box goes as far along its line as Unity's");
            Assert.Less(Mathf.Abs(Vector2.Dot(From(slid, Joints + 29, 8), new Vector2(Mathf.Sin(60 * Mathf.Deg2Rad), -Mathf.Cos(60 * Mathf.Deg2Rad)))), 0.01f, "...along 60 degrees alone");
            Assert.Less(Vector2.Distance(From(ownWheel, UnityJoints + 33, 8), From(wheel, Joints + 33, 8)), 0.01f, "the wheel sinks on its suspension as Unity's does");
            Assert.AreEqual(ownSpun, spun[0], 2, "the wheel's motor turns it as fast as Unity's, the same way round");
            Assert.AreEqual(180, Math.Abs(spun[0]), 2, "...at 180 degrees a second");
            Assert.AreEqual(-7, fallen[0], 0.05, "the braked box falls at 12 - 5 a second each second");
            Assert.AreEqual(fallen[1], fallen[0], 0.05, "...as Unity's does");
            Assert.Less(Turned(soft), -5f, "the box's weight turns it down on the soft weld");
            Assert.AreEqual(0.25f, Vector2.Distance(new Vector2(Joints + 40.75f, 8), soft.transform.position), 0.005f, "...about its edge, which the weld holds");
            Assert.AreEqual(Turned(ownSoft), Turned(soft), 0.5f, "...as far as Unity's");
            Assert.Less(Vector2.Distance(From(ownSoft, UnityJoints + 41, 8), From(soft, Joints + 41, 8)), 0.01f, "...where Unity's is");
        }

        // Plain C# (this test) reads each rig's joint and body through the package's components as the frame has them,
        // and Unity's own twin through Unity's: the same members, as near as the two engines' rests are. The limited
        // hinge's jointAngle on its limit (1 degree), the spinner's and the wheel's jointSpeed (1 and 2 degrees a
        // second, as the turning tests), the slid box's and the wheel's jointTranslation (2 and 1 centimeters), what the
        // rope, the spring, the limited hinge and the soft weld hold their bodies by (0.5 newtons, 0.2 newton meters of
        // the weld's torque), and each body's rotation (1 degree), position (3 centimeters) and speed (0.05 meters a
        // second). A read of zero, of the Inspector's or of another body's, would part them
        [UnityTest]
        public IEnumerator PlainCSharpReadsEachJointAsUnitysOwnReadsItsTwin()
        {
            var names = new[] { "Limited", "Spinner", "Roped", "Sprung", "Slid", "Wheel", "Axle", "Soft" };
            var twins = names.Select(Twins).ToArray();
            yield return Until(() => twins.All(t => Shown(t.simulated)), 30, "the match to show the rigs");
            foreach (var (item, own) in twins)
            {
                if (item.name == "Spinner" || item.name == "Wheel") continue; // Turning: they rest nowhere
                yield return Resting(item, 20, item.name);
                yield return Resting(own, 20, own.name);
            }
            yield return Until(() => Time.frameCount % 2 == 0, 1, "a frame");
            var said = new System.Text.StringBuilder($"[measured] plain C#'s reads of the 2D joints, Unity {Application.unityVersion}:");
            void Same(string what, float simulation, float unity, float within)
            {
                said.Append($" {what} {simulation:F4} (Unity's {unity:F4});");
                Assert.AreEqual(unity, simulation, within, what + " reads as Unity's twin's");
            }
            GameObject Of(string name, bool simulated) { var t = twins[Array.IndexOf(names, name)]; return simulated ? t.simulated : t.own; }
            var limited = Of("Limited", true).GetComponent<PurrHingeJoint2D>();
            var ownLimited = Of("Limited", false).GetComponent<HingeJoint2D>();
            Same("the limited hinge's jointAngle", limited.jointAngle, ownLimited.jointAngle, 1f);
            Same("...its jointSpeed", limited.jointSpeed, ownLimited.jointSpeed, 1f);
            Same("...its reactionForce", limited.reactionForce.magnitude, ownLimited.reactionForce.magnitude, 0.5f);
            Same("the spinner's jointSpeed", Of("Spinner", true).GetComponent<PurrHingeJoint2D>().jointSpeed, Of("Spinner", false).GetComponent<HingeJoint2D>().jointSpeed, 1f);
            Same("...its body's angularVelocity", Of("Spinner", true).GetComponent<PurrRigidbody2D>().angularVelocity, Of("Spinner", false).GetComponent<Rigidbody2D>().angularVelocity, 1f);
            Same("the rope's reactionForce", Of("Roped", true).GetComponent<PurrDistanceJoint2D>().reactionForce.magnitude, Of("Roped", false).GetComponent<DistanceJoint2D>().reactionForce.magnitude, 0.5f);
            Same("the spring's reactionForce", Of("Sprung", true).GetComponent<PurrSpringJoint2D>().reactionForce.magnitude, Of("Sprung", false).GetComponent<SpringJoint2D>().reactionForce.magnitude, 0.5f);
            Same("the slider's jointTranslation", Of("Slid", true).GetComponent<PurrSliderJoint2D>().jointTranslation, Of("Slid", false).GetComponent<SliderJoint2D>().jointTranslation, 0.02f);
            Same("...its jointSpeed", Of("Slid", true).GetComponent<PurrSliderJoint2D>().jointSpeed, Of("Slid", false).GetComponent<SliderJoint2D>().jointSpeed, 0.05f);
            var wheel = Of("Axle", true).GetComponent<PurrWheelJoint2D>();
            var ownWheel = Of("Axle", false).GetComponent<WheelJoint2D>();
            Same("the wheel's jointSpeed", wheel.jointSpeed, ownWheel.jointSpeed, 2f);
            Same("...its jointTranslation", wheel.jointTranslation, ownWheel.jointTranslation, 0.01f);
            Same("...its jointLinearSpeed", wheel.jointLinearSpeed, ownWheel.jointLinearSpeed, 0.05f);
            var soft = Of("Soft", true).GetComponent<PurrFixedJoint2D>();
            var ownSoft = Of("Soft", false).GetComponent<FixedJoint2D>();
            Same("the soft weld's reactionForce", soft.reactionForce.magnitude, ownSoft.reactionForce.magnitude, 0.5f);
            Same("...its reactionTorque", soft.reactionTorque, ownSoft.reactionTorque, 0.2f);
            Same("...its referenceAngle", soft.referenceAngle, ownSoft.referenceAngle, 0.01f);
            foreach (var (item, own) in twins)
            {
                var body = item.GetComponent<PurrRigidbody2D>();
                var ownBody = own.GetComponent<Rigidbody2D>();
                Same($"{item.name}'s rotation", Mathf.DeltaAngle(0, body.rotation), Mathf.DeltaAngle(0, ownBody.rotation), item.name == "Spinner" || item.name == "Wheel" ? 360f : 1f);
                Same($"...its position.y", body.position.y, ownBody.position.y, 0.03f);
                Same($"...its position.x from its rig", body.position.x - Joints, ownBody.position.x - UnityJoints, 0.03f);
                Same($"...its linearVelocity", body.linearVelocity.magnitude, ownBody.linearVelocity.magnitude, 0.05f);
            }
            Debug.Log(said.ToString());
        }

        // Bodies sent to a place over a step (Rigidbody2D.MovePosition and MoveRotation, the
        // Box2D package's Target), each by its Mover2D, beside its twin, which UnityOnlyPhysics keeps Unity's own and
        // Moving2D sends the same way: a kinematic platform sent 3 meters is there to the bit and takes the crate on it
        // along as Unity's does; a falling crate sent a meter up is there less what gravity pulled it in the step, and
        // falls as fast as before, as Unity's; a kinematic box going along x, sent up and turned a quarter in one step,
        // is there, no further along x, and goes on along x after, as Unity's
        [UnityTest]
        public IEnumerator BodiesSentToAPlaceGoThereAsUnitysOwnDo()
        {
            var (platform, ownPlatform) = Twins("Platform");
            var (rider, ownRider) = Twins("Rider");
            var (lifted, ownLifted) = Twins("Lifted");
            var (sent, ownSent) = Twins("Sent");
            var (swung, ownSwung) = Twins("Swung");
            yield return Until(() => Shown(platform) && Shown(rider) && Shown(lifted) && Shown(sent) && Shown(swung), 30, "the match to show the movers");
            var movers = new[] { platform, lifted, sent, swung }.Select(o => o.GetComponent<Yard2D.Mover2D>()).ToArray();
            var own = new[] { ownPlatform, ownLifted, ownSent, ownSwung }.Select(o => o.GetComponent<Yard2D.Moving2D>()).ToArray();
            yield return Until(() => movers.All(m => m.ticks > 75), 30, "the movers' 75 ticks");
            yield return Until(() => own.All(m => m.steps > 75), 30, "Unity's movers' 75 steps");
            yield return Resting(rider, 20, "the Rider");
            yield return Resting(ownRider, 20, "Unity's Rider");
            float Along(GameObject o, float from) => o.transform.position.x - from;
            Debug.Log($"[measured] bodies sent to a place, Unity {Application.unityVersion}: the platform went {Along(platform, 500):F5}, the crate on it rests {Along(rider, 500):F4} along, Unity's {Along(ownPlatform, 540):F5} and {Along(ownRider, 540):F4}; " +
                      $"the falling crate sent up went {movers[1].landed.y - movers[1].sentFrom.y:F5} at {movers[1].sentSpeed.y:F4} m/s and goes {movers[1].landedSpeed.y:F4}, Unity's {own[1].landed.y - own[1].sentFrom.y:F5}, {own[1].sentSpeed.y:F4} and {own[1].landedSpeed.y:F4}; " +
                      $"the box sent up went ({movers[2].landed.x - movers[2].sentFrom.x:F5}, {movers[2].landed.y - movers[2].sentFrom.y:F5}), turned {movers[2].landedAngle:F4}, going {movers[2].landedSpeed}, Unity's ({own[2].landed.x - own[2].sentFrom.x:F5}, {own[2].landed.y - own[2].sentFrom.y:F5}), {own[2].landedAngle:F4}, {own[2].landedSpeed}; " +
                      $"the box turned about its centre went ({movers[3].landed.x - movers[3].sentFrom.x:F5}, {movers[3].landed.y - movers[3].sentFrom.y:F5}), turned {movers[3].landedAngle:F4}, Unity's ({own[3].landed.x - own[3].sentFrom.x:F5}, {own[3].landed.y - own[3].sentFrom.y:F5}), {own[3].landedAngle:F4}");
            // The platform: 60 steps of 5 cm
            Assert.AreEqual(3, Along(platform, 500), 1e-3f, "the platform is where it was sent");
            Assert.AreEqual(Along(ownPlatform, 540), Along(platform, 500), 1e-3f, "...as Unity's is");
            Assert.AreEqual(0.05f, movers[0].landed.x - movers[0].sentFrom.x, 1e-4f, "...5 cm on after the step that took it");
            Assert.AreEqual(1.35f, rider.transform.position.y, 0.03f, "the crate is on it");
            Assert.AreEqual(Along(ownRider, 540), Along(rider, 500), 0.1f, "...taken along as far as Unity's");
            // The falling crate: a meter up less gravity's pull in the step (Unity's one step against Box2D's substeps:
            // 9.81 by 0.02 s squared, 3.9 mm, or 5/8 of it), as fast as before after it
            Assert.AreEqual(own[1].landed.y - own[1].sentFrom.y, movers[1].landed.y - movers[1].sentFrom.y, 0.003f, "the falling crate went up as Unity's did");
            Assert.Less(movers[1].landed.y - movers[1].sentFrom.y, 1, "...less what gravity pulled it");
            Assert.Less(movers[1].sentSpeed.y, -2, "it was falling");
            Assert.AreEqual(movers[1].sentSpeed.y, movers[1].landedSpeed.y, 1e-4f, "...and falls as fast after");
            Assert.AreEqual(own[1].sentSpeed.y, own[1].landedSpeed.y, 1e-4f, "...as Unity's does");
            // The kinematic box: a meter up and no further along, a quarter turned, and going along x again
            Assert.AreEqual(0, movers[2].landed.x - movers[2].sentFrom.x, 1e-4f, "the box sent up is no further along x");
            Assert.AreEqual(1, movers[2].landed.y - movers[2].sentFrom.y, 1e-4f, "...and a meter up");
            Assert.AreEqual(own[2].landed.x - own[2].sentFrom.x, movers[2].landed.x - movers[2].sentFrom.x, 1e-3f, "...as Unity's");
            Assert.AreEqual(own[2].landed.y - own[2].sentFrom.y, movers[2].landed.y - movers[2].sentFrom.y, 1e-3f, "...as Unity's");
            Assert.AreEqual(90, movers[2].landedAngle, 0.01f, "...turned a quarter");
            Assert.AreEqual(own[2].landedAngle, movers[2].landedAngle, 0.01f, "...as Unity's");
            Assert.AreEqual(1, movers[2].landedSpeed.x, 1e-4f, "...going along x again");
            Assert.AreEqual(own[2].landedSpeed.x, movers[2].landedSpeed.x, 1e-4f, "...as Unity's");
            // The dynamic box whose collider is a meter off its place, turned 22.5 degrees: about its centre, as Unity's
            // 2D turns one, its place swung round it, and still after
            var swing = movers[3].landed - movers[3].sentFrom;
            var ownSwing = own[3].landed - own[3].sentFrom;
            Assert.AreEqual(1 - Mathf.Cos(22.5f * Mathf.Deg2Rad), swing.x, 1e-4f, "the turned box's place went round its centre");
            Assert.AreEqual(-Mathf.Sin(22.5f * Mathf.Deg2Rad), swing.y, 1e-4f, "...");
            Assert.AreEqual(ownSwing.x, swing.x, 1e-4f, "...as Unity's");
            Assert.AreEqual(ownSwing.y, swing.y, 1e-4f, "...as Unity's");
            Assert.AreEqual(22.5f, movers[3].landedAngle, 1e-3f, "...turned 22.5 degrees");
            Assert.AreEqual(own[3].landedAngle, movers[3].landedAngle, 1e-3f, "...as Unity's");
            Assert.AreEqual(0, movers[3].landedSpeed.magnitude, 1e-4f, "...and still");
            Assert.AreEqual(own[3].landedSpeed.magnitude, movers[3].landedSpeed.magnitude, 1e-4f, "...as Unity's");
        }

        // Bodies pushed at a point go and turn as Unity's own do, and what they read of their place's speed and their
        // center of mass is what Unity's read (Pointer2D, Pointing2D; boxes of a kilogram, whose inertia is a sixth)
        [UnityTest]
        public IEnumerator BodiesPushedAtAPointTurnAsUnitysOwnDo()
        {
            var names = new[] { "PushedSide", "ForcedSide", "PushedShort", "Gauged", "Paired" };
            var twins = names.Select(Twins).ToArray();
            yield return Until(() => twins.All(t => Shown(t.simulated)), 30, "the match to show the pointers");
            var pointers = twins.Select(t => t.simulated.GetComponent<Yard2D.Pointer2D>()).ToArray();
            var own = twins.Select(t => t.own.GetComponent<Yard2D.Pointing2D>()).ToArray();
            yield return Until(() => pointers.All(p => p.ticks > 5), 30, "the pointers' 5 ticks");
            yield return Until(() => own.All(p => p.steps > 5), 30, "Unity's pointers' 5 steps");
            string Of(int i) => $"{names[i]} {pointers[i].speed} {pointers[i].spin:F3} point {pointers[i].point} relative {pointers[i].relative} center {pointers[i].center} world {pointers[i].worldCenter - pointers[i].place}, " +
                                $"Unity's {own[i].speed} {own[i].spin:F3} point {own[i].point} relative {own[i].relative} center {own[i].center} world {own[i].worldCenter - own[i].place}";
            Debug.Log($"[measured] bodies pushed at a point, Unity {Application.unityVersion}, a step {Time.fixedDeltaTime}: " + string.Join("; ", names.Select((n, i) => Of(i))));
            float dt = Time.fixedDeltaTime;
            float Degrees(float radians) => radians * Mathf.Rad2Deg;
            // Pushed at the side at once: 10 m/s up, turning 5 / (1/6) = 30 rad/s; as a force, a step's worth of it
            Assert.AreEqual(10, pointers[0].speed.y, 1e-3f, "the box pushed at its side goes up");
            Assert.AreEqual(Degrees(30), pointers[0].spin, 0.05f, "...and turns about its middle");
            Assert.AreEqual(10 * dt, pointers[1].speed.y, 1e-4f, "the box pushed by a force goes a step's worth of it");
            Assert.AreEqual(Degrees(30 * dt), pointers[1].spin, 0.01f, "...and turns as much");
            // Pushed at its place, a meter short of its center: (0, 5) turns it -5 / (1/6) = -30 rad/s
            Assert.AreEqual(5, pointers[2].speed.y, 1e-3f, "the box pushed short of its center goes up");
            Assert.AreEqual(Degrees(-30), pointers[2].spin, 0.05f, "...and turns about its center, the other way");
            for (int i = 0; i < 3; i++)
            {
                Assert.AreEqual(own[i].speed.x, pointers[i].speed.x, 1e-3f, $"{names[i]} goes as Unity's");
                Assert.AreEqual(own[i].speed.y, pointers[i].speed.y, 1e-3f, $"{names[i]} goes as Unity's");
                Assert.AreEqual(own[i].spin, pointers[i].spin, 0.05f, $"{names[i]} turns as Unity's");
            }
            // The one going and turning: its center a meter along its own x, its place going at its center's speed
            // less the turn's of the meter between them, by both names
            var gauged = pointers[3];
            Assert.AreEqual(1, gauged.center.x, 1e-4f, "its center is a meter along its own x");
            Assert.AreEqual(0, gauged.center.y, 1e-4f, "...");
            var turned = Quaternion.Euler(0, 0, gauged.angle) * Vector3.right;
            Assert.AreEqual(turned.x, (gauged.worldCenter - gauged.place).x, 1e-4f, "...and its world center that turned with it");
            Assert.AreEqual(turned.y, (gauged.worldCenter - gauged.place).y, 1e-4f, "...");
            var arm = gauged.place - gauged.worldCenter;
            var expected = gauged.speed + new Vector2(-arm.y, arm.x) * gauged.spin * Mathf.Deg2Rad;
            Assert.AreEqual(expected.x, gauged.point.x, 1e-4f, "its place goes at its center's speed and its turn's");
            Assert.AreEqual(expected.y, gauged.point.y, 1e-4f, "...");
            Assert.AreEqual(gauged.point, gauged.relative, "...and GetRelativePointVelocity of nothing is the same point");
            Assert.AreEqual(own[3].center.x, gauged.center.x, 1e-4f, "...as Unity's center");
            Assert.AreEqual(own[3].center.y, gauged.center.y, 1e-4f, "...");
            Assert.AreEqual(own[3].point.x, gauged.point.x, 1e-3f, "...as Unity's place goes");
            Assert.AreEqual(own[3].point.y, gauged.point.y, 1e-3f, "...");
            Assert.AreEqual(own[3].relative.x, gauged.relative.x, 1e-3f, "...");
            Assert.AreEqual(own[3].relative.y, gauged.relative.y, 1e-3f, "...");
            Assert.AreEqual((own[3].worldCenter - own[3].place).x, (gauged.worldCenter - gauged.place).x, 1e-3f, "...as Unity's world center");
            Assert.AreEqual((own[3].worldCenter - own[3].place).y, (gauged.worldCenter - gauged.place).y, 1e-3f, "...");
            // The box and the circle: the center their areas give, 2 * (pi/4) / (1 + pi/4) up
            var up = 2 * (Mathf.PI / 4) / (1 + Mathf.PI / 4);
            Assert.AreEqual(0, pointers[4].center.x, 1e-4f, "the box and circle's center is over its place");
            Assert.AreEqual(up, pointers[4].center.y, 1e-4f, "...where their areas put it");
            Assert.AreEqual(own[4].center.y, pointers[4].center.y, 1e-4f, "...as Unity's");
            Assert.AreEqual(up, (pointers[4].worldCenter - pointers[4].place).y, 1e-4f, "...and in the world's frame");
            Assert.AreEqual(Vector2.zero, pointers[4].point, "...and its place, still, goes nowhere");
        }

        // A rotation code sets reads back as it was set, as Unity's own does: the simulation turns the body by the
        // framework's own sines and reads it back by Box2D's arctangent, within two thousandths of a degree (it read
        // 22.564 before)
        [UnityTest]
        public IEnumerator ARotationSetReadsBackAsSet()
        {
            var (turned, ownTurned) = Twins("Turned");
            yield return Until(() => Shown(turned), 30, "the match to show the turned box");
            var pointer = turned.GetComponent<Yard2D.Pointer2D>();
            var own = ownTurned.GetComponent<Yard2D.Pointing2D>();
            yield return Until(() => pointer.ticks > 5, 30, "the turned box's 5 ticks");
            yield return Until(() => own.steps > 5, 30, "Unity's turned box's 5 steps");
            Debug.Log($"[measured] a rotation set to 22.5, Unity {Application.unityVersion}: the simulation's reads back {pointer.angle:F6}, Unity's own {own.angle:F6}");
            Assert.AreEqual(22.5f, pointer.angle, 1e-4f, "the rotation set reads back as set");
            Assert.AreEqual(own.angle, pointer.angle, 1e-4f, "...as Unity's does");
            Assert.AreEqual(22.5f, turned.transform.eulerAngles.z, 1e-3f, "...and the object is shown turned so");
        }

        // A scene's body is where the scene has it from the first tick, before any step, as Unity's own is: code in its
        // first FixedUpdate reads its place and its turn (Box2D's PlaceAtSpawn; a body placed
        // at its first step alone was at the origin, unturned, until then)
        [UnityTest]
        public IEnumerator ABodyIsWhereTheSceneHasItInItsFirstTick()
        {
            var names = new[] { "PushedSide", "ForcedSide", "PushedShort", "Gauged", "Paired", "Turned" };
            var twins = names.Select(Twins).ToArray();
            yield return Until(() => twins.All(t => Shown(t.simulated)), 30, "the match to show the pointers");
            var pointers = twins.Select(t => t.simulated.GetComponent<Yard2D.Pointer2D>()).ToArray();
            var own = twins.Select(t => t.own.GetComponent<Yard2D.Pointing2D>()).ToArray();
            yield return Until(() => pointers.All(p => p.ticks > 1) && own.All(p => p.steps > 1), 30, "the pointers' first ticks");
            Debug.Log($"[measured] where a body is in its first tick, Unity {Application.unityVersion}: " +
                      string.Join("; ", names.Select((n, i) => $"{n} {pointers[i].firstPlace} {pointers[i].firstAngle:F4}, Unity's {own[i].firstPlace} {own[i].firstAngle:F4}")));
            for (int i = 0; i < names.Length; i++)
            {
                Assert.AreEqual(580 + 4 * i, pointers[i].firstPlace.x, 1e-4f, $"{names[i]} is where the scene has it in its first tick");
                Assert.AreEqual(5, pointers[i].firstPlace.y, 1e-4f, "...");
                Assert.AreEqual(own[i].firstPlace.x - 40, pointers[i].firstPlace.x, 1e-4f, "...as Unity's own is");
                Assert.AreEqual(own[i].firstAngle, pointers[i].firstAngle, 1e-3f, "...turned as Unity's own is");
            }
            Assert.AreEqual(10, pointers[5].firstAngle, 1e-3f, "the box turned in the scene is turned in its first tick");
        }

        // The ground check and its family, asked of a crate at rest on a floor with a trigger on the Water layer over its
        // side, of the crate and of the trigger, answer as Unity's own do (IsTouching,
        // IsTouchingLayers, GetContacts of a body, a collider and Physics2D; a trigger counts from both sides and by its
        // layer, GetContacts' points are where solids touch, its colliders each once)
        [UnityTest]
        public IEnumerator TheGroundCheckAnswersAsUnitysOwnDoes()
        {
            var (crate, ownCrate) = Twins("Grounded");
            yield return Until(() => Shown(crate), 30, "the match to show the grounded crate");
            var asked = crate.GetComponent<Yard2D.Grounder2D>();
            var own = ownCrate.GetComponent<Yard2D.Grounding2D>();
            yield return Until(() => asked.ticks > 10 && own.steps > 10, 30, "the crates' 10th ticks");
            Debug.Log($"[measured] the ground check, Unity {Application.unityVersion}: the simulation's grounded {asked.grounded} wet {asked.wet} " +
                      $"on layer 8 {asked.nowhere} on the floor {asked.onFloor} points {asked.points} normal {asked.normal} colliders {asked.colliders} " +
                      $"in an array of one {asked.fitted}; the trigger has it {asked.triggerHasIt}, on Default {asked.triggerOnDefault}, holds {asked.inTrigger}. " +
                      $"Unity's own: grounded {own.grounded} wet {own.wet} on layer 8 {own.nowhere} on the floor {own.onFloor} points {own.points} " +
                      $"normal {own.normal} colliders {own.colliders} in an array of one {own.fitted}; the trigger has it {own.triggerHasIt}, " +
                      $"on Default {own.triggerOnDefault}, holds {own.inTrigger}");
            Assert.IsTrue(asked.grounded && asked.wet && !asked.nowhere && asked.onFloor, "the crate is on the floor and in the water, not on layer 8");
            Assert.AreEqual(2, asked.points, "two points where the floor holds the crate up");
            Assert.AreEqual(1, asked.normal.y, 1e-4f, "...pushing it up");
            Assert.AreEqual(2, asked.colliders, "the floor and the trigger, once each");
            Assert.AreEqual(1, asked.fitted, "an array of one filled with one");
            Assert.IsTrue(asked.triggerHasIt && asked.triggerOnDefault, "the trigger has the crate in it, which is on Default");
            Assert.AreEqual(1, asked.inTrigger, "...once");
            Assert.AreEqual((own.grounded, own.wet, own.nowhere, own.onFloor, own.triggerHasIt, own.triggerOnDefault),
                (asked.grounded, asked.wet, asked.nowhere, asked.onFloor, asked.triggerHasIt, asked.triggerOnDefault), "...as Unity's own says");
            Assert.AreEqual((own.points, own.colliders, own.fitted, own.inTrigger), (asked.points, asked.colliders, asked.fitted, asked.inTrigger), "...as many as Unity's own");
            Assert.AreEqual(own.normal.y, asked.normal.y, 1e-4f, "...and Unity's normal");
        }

        // The questions of a shape of a box held still over a floor, with a child's circle by
        // it, a ball beyond and a box over its side: OverlapPoint with no skin, ClosestPoint and Distance with Unity's
        // Default Contact Offset on polygons, as Unity's own 2D answers them of the same
        [UnityTest]
        public IEnumerator TheShapeQuestionsAnswerAsUnitysOwnDo()
        {
            var (probed, ownProbed) = Twins("Probed");
            yield return Until(() => Shown(probed), 30, "the match to show the probed box");
            var asked = probed.GetComponent<Yard2D.Prober2D>();
            var own = ownProbed.GetComponent<Yard2D.Probing2D>();
            yield return Until(() => asked.ticks > 3 && own.steps > 3, 30, "the boxes' 3rd ticks");
            Debug.Log($"[measured] the questions of a shape, Unity {Application.unityVersion}: the simulation's on the edge {asked.onEdge} 5 mm out {asked.outBy5mm} " +
                      $"the body has the knob {asked.bodyHasKnob} the box has it {asked.boxHasKnob}; closest above {asked.above:F4} by the knob {asked.nearKnob:F4} " +
                      $"below {asked.below:F4}; to the floor {asked.floorDistance:F4} normal {asked.floorNormal:F4} a {asked.floorPointA:F4} b {asked.floorPointB:F4} " +
                      $"valid {asked.floorValid}; the body to the ball {asked.bodyToBall:F4} normal {asked.ballNormal:F4}, the box {asked.boxToBall:F4}; over " +
                      $"{asked.overDistance:F4} normal {asked.overNormal:F4} a {asked.overPointA:F4} b {asked.overPointB:F4} overlapped {asked.overlapped}. " +
                      $"Unity's own: on the edge {own.onEdge} 5 mm out {own.outBy5mm} the body has the knob {own.bodyHasKnob} the box has it {own.boxHasKnob}; " +
                      $"closest above {own.above:F4} by the knob {own.nearKnob:F4} below {own.below:F4}; to the floor {own.floorDistance:F4} normal " +
                      $"{own.floorNormal:F4} a {own.floorPointA:F4} b {own.floorPointB:F4} valid {own.floorValid}; the body to the ball {own.bodyToBall:F4} " +
                      $"normal {own.ballNormal:F4}, the box {own.boxToBall:F4}; over {own.overDistance:F4} normal {own.overNormal:F4} a {own.overPointA:F4} " +
                      $"b {own.overPointB:F4} overlapped {own.overlapped}");
            Assert.IsTrue(asked.onEdge && !asked.outBy5mm, "a point on the box's edge is in it, one 5 mm out isn't");
            Assert.IsTrue(asked.bodyHasKnob && !asked.boxHasKnob, "the body has the point in its child's circle, the box doesn't");
            AssertNear(new Vector2(0, 0.51f), asked.above, "the box's top with its skin");
            AssertNear(new Vector2(2, 0.5f), asked.nearKnob, "the circle's top, no skin");
            AssertNear(new Vector2(0, -0.51f), asked.below, "the box's bottom with its skin");
            Assert.AreEqual(2.48f, asked.floorDistance, 1e-3f, "2.5 less both skins");
            AssertNear(new Vector2(0, 1), asked.floorNormal, "from the floor up to the box");
            AssertNear(new Vector2(0, -0.51f), asked.floorPointA, "...at the middle of the box's bottom");
            AssertNear(new Vector2(0, -2.99f), asked.floorPointB, "...and of the floor's top under it");
            Assert.IsTrue(asked.floorValid);
            Assert.AreEqual(2, asked.bodyToBall, 1e-3f, "the body's nearest is its circle, 2 from the ball");
            AssertNear(new Vector2(-1, 0), asked.ballNormal, "from the ball back");
            Assert.AreEqual(3.99f, asked.boxToBall, 1e-3f, "the box's own, with its skin");
            Assert.AreEqual(-0.22f, asked.overDistance, 1e-3f, "over by 0.2, and both skins");
            AssertNear(new Vector2(-1, 0), asked.overNormal, "from the box into the one over it");
            AssertNear(new Vector2(-0.51f, 0), asked.overPointA, "...at the middle of their faces");
            AssertNear(new Vector2(-0.29f, 0), asked.overPointB, "...");
            Assert.IsTrue(asked.overlapped);
            Assert.AreEqual((own.onEdge, own.outBy5mm, own.bodyHasKnob, own.boxHasKnob, own.floorValid, own.overlapped),
                (asked.onEdge, asked.outBy5mm, asked.bodyHasKnob, asked.boxHasKnob, asked.floorValid, asked.overlapped), "...as Unity's own says");
            foreach (var (mine, its, what) in new[] { (asked.above, own.above, "above"), (asked.nearKnob, own.nearKnob, "by the knob"), (asked.below, own.below, "below"),
                         (asked.floorNormal, own.floorNormal, "the floor's normal"), (asked.floorPointA, own.floorPointA, "the floor's a"),
                         (asked.floorPointB, own.floorPointB, "the floor's b"), (asked.ballNormal, own.ballNormal, "the ball's normal"),
                         (asked.overNormal, own.overNormal, "the normal over"), (asked.overPointA, own.overPointA, "a over"), (asked.overPointB, own.overPointB, "b over") })
                AssertNear(its, mine, what + ", as Unity's own");
            Assert.AreEqual(own.floorDistance, asked.floorDistance, 1e-3f, "...Unity's own distance to the floor");
            Assert.AreEqual(own.bodyToBall, asked.bodyToBall, 1e-3f, "...to the ball");
            Assert.AreEqual(own.boxToBall, asked.boxToBall, 1e-3f, "...the box's");
            Assert.AreEqual(own.overDistance, asked.overDistance, 1e-3f, "...over");
        }

        // The casts of a collider's own shape of a box held still with a child's circle by it,
        // before a trigger, a wall on Ignore Raycast, water and a wall: a collider's and a body's Cast 0.005 short of a
        // face, at the middle of where the faces meet, a collider's Raycast from the middle of its bounds, as Unity's own
        // 2D answers them of the same
        [UnityTest]
        public IEnumerator TheCastsOfAColliderAnswerAsUnitysOwnDo()
        {
            var (caster, ownCaster) = Twins("Caster");
            yield return Until(() => Shown(caster), 30, "the match to show the caster");
            var asked = caster.GetComponent<Yard2D.Caster2D>();
            var own = ownCaster.GetComponent<Yard2D.Casting2D>();
            yield return Until(() => asked.ticks > 3 && own.steps > 3, 30, "the casters' 3rd ticks");
            string Said(int casts, float castDistance, float castFraction, Vector2 castPoint, Vector2 castNormal, Vector2 castCentroid, bool triggerFirst,
                        int siblings, float siblingDistance, int left, int bodyCasts, float bodyFirst, float bodyLast, int listedCasts, float listedFirst,
                        float listedLast, int rays, float rayDistance, float rayFraction, Vector2 rayPoint, Vector2 rayNormal, bool knobFirst, int wet,
                        float wetDistance, float wetFraction, int knobRays, float knobDistance, bool boxMet, int down, int fitted) =>
                $"cast {casts}: {castDistance:F4} ({castFraction:F4}) at {castPoint:F4} normal {castNormal:F4} centroid {castCentroid:F4} the trigger " +
                $"{triggerFirst}; siblings {siblings}: {siblingDistance:F4}; left {left}; the body's {bodyCasts}: {bodyFirst:F4} to {bodyLast:F4}; listed " +
                $"{listedCasts}: {listedFirst:F4}, last fraction {listedLast:F4}; rays {rays}: {rayDistance:F4} ({rayFraction:F4}) at {rayPoint:F4} normal " +
                $"{rayNormal:F4} the circle {knobFirst}; wet {wet}: {wetDistance:F4} ({wetFraction:F4}); the circle's {knobRays}: {knobDistance:F4} the box " +
                $"{boxMet}; down {down}; fitted {fitted}";
            Debug.Log($"[measured] the casts of a collider, Unity {Application.unityVersion}: the simulation's " +
                      Said(asked.casts, asked.castDistance, asked.castFraction, asked.castPoint, asked.castNormal, asked.castCentroid, asked.triggerFirst,
                           asked.siblings, asked.siblingDistance, asked.left, asked.bodyCasts, asked.bodyFirst, asked.bodyLast, asked.listedCasts,
                           asked.listedFirst, asked.listedLast, asked.rays, asked.rayDistance, asked.rayFraction, asked.rayPoint, asked.rayNormal,
                           asked.knobFirst, asked.wet, asked.wetDistance, asked.wetFraction, asked.knobRays, asked.knobDistance, asked.boxMet, asked.down,
                           asked.fitted) + ". Unity's own: " +
                      Said(own.casts, own.castDistance, own.castFraction, own.castPoint, own.castNormal, own.castCentroid, own.triggerFirst, own.siblings,
                           own.siblingDistance, own.left, own.bodyCasts, own.bodyFirst, own.bodyLast, own.listedCasts, own.listedFirst, own.listedLast,
                           own.rays, own.rayDistance, own.rayFraction, own.rayPoint, own.rayNormal, own.knobFirst, own.wet, own.wetDistance, own.wetFraction,
                           own.knobRays, own.knobDistance, own.boxMet, own.down, own.fitted));
            Assert.AreEqual((4, 5, 0, 8, 5, 5, 1, 1, 0, 1), (asked.casts, asked.siblings, asked.left, asked.bodyCasts, asked.listedCasts, asked.rays, asked.wet,
                asked.knobRays, asked.down, asked.fitted), "how many each met");
            Assert.AreEqual(2.895f, asked.castDistance, 1e-3f, "the trigger, 0.005 short of its face");
            Assert.AreEqual(0.2895f, asked.castFraction, 1e-4f, "...of the 10 asked");
            AssertNear(new Vector2(3.3975f, 0.3f), asked.castPoint, "...at the middle of where the faces meet");
            AssertNear(new Vector2(-1, 0), asked.castNormal, "...facing back");
            AssertNear(new Vector2(2.895f, 0), asked.castCentroid, "...the body moved along");
            Assert.IsTrue(asked.triggerFirst && asked.knobFirst && asked.boxMet, "the trigger first; the circle first of the ray; the box of the circle's");
            Assert.AreEqual(1.255f, asked.siblingDistance, 1e-3f, "the circle, where siblings are met");
            Assert.AreEqual(1.155f, asked.bodyFirst, 1e-3f, "the body's circle to the trigger");
            Assert.AreEqual(3.995f, asked.bodyLast, 1e-3f, "...its box to the wall");
            Assert.AreEqual(1.255f, asked.listedFirst, 1e-3f, "the list's first");
            Assert.AreEqual(3.995f, asked.listedLast, 1e-3f, "...its last fraction, the distance where none was asked");
            Assert.AreEqual(1.75f, asked.rayDistance, 1e-3f, "the ray from the box's middle to the circle");
            Assert.AreEqual(0.175f, asked.rayFraction, 1e-4f, "...of the 10 asked");
            AssertNear(new Vector2(1.75f, 0.3f), asked.rayPoint, "...on its face");
            AssertNear(new Vector2(-1, 0), asked.rayNormal, "...facing back");
            Assert.AreEqual(4.15f, asked.wetDistance, 1e-3f, "the water on layer 4");
            Assert.AreEqual(4.15f, asked.wetFraction, 1e-3f, "...its fraction the distance where none was asked");
            Assert.AreEqual(1.5f, asked.knobDistance, 1e-3f, "the circle's ray to the box");
            Assert.AreEqual((own.casts, own.siblings, own.left, own.bodyCasts, own.listedCasts, own.rays, own.wet, own.knobRays, own.down, own.fitted),
                (asked.casts, asked.siblings, asked.left, asked.bodyCasts, asked.listedCasts, asked.rays, asked.wet, asked.knobRays, asked.down, asked.fitted),
                "...as many as Unity's own");
            Assert.AreEqual((own.triggerFirst, own.knobFirst, own.boxMet), (asked.triggerFirst, asked.knobFirst, asked.boxMet), "...the same met");
            foreach (var (mine, its, what) in new[] { (asked.castPoint, own.castPoint, "the cast's point"), (asked.castNormal, own.castNormal, "the cast's normal"),
                         (asked.castCentroid, own.castCentroid, "the cast's centroid"), (asked.rayPoint, own.rayPoint, "the ray's point"),
                         (asked.rayNormal, own.rayNormal, "the ray's normal") })
                AssertNear(its, mine, what + ", as Unity's own");
            foreach (var (mine, its, what) in new[] { (asked.castDistance, own.castDistance, "the cast's distance"), (asked.castFraction, own.castFraction, "its fraction"),
                         (asked.siblingDistance, own.siblingDistance, "the siblings'"), (asked.bodyFirst, own.bodyFirst, "the body's first"),
                         (asked.bodyLast, own.bodyLast, "the body's last"), (asked.listedFirst, own.listedFirst, "the list's first"),
                         (asked.listedLast, own.listedLast, "the list's last fraction"), (asked.rayDistance, own.rayDistance, "the ray's distance"),
                         (asked.rayFraction, own.rayFraction, "its fraction"), (asked.wetDistance, own.wetDistance, "the water's"),
                         (asked.wetFraction, own.wetFraction, "its fraction"), (asked.knobDistance, own.knobDistance, "the circle's ray") })
                Assert.AreEqual(its, mine, 1e-3f, what + ", as Unity's own");
        }

        // Colliders with no Rigidbody2D that their own code moves by their Transforms (the Box2D
        // glue's StaticAtTransform), each with a crate on it, beside its twin, which UnityOnlyPhysics keeps Unity's own and
        // Lifting2D moves the same way: each is where its code put it, and its crate is lifted a meter with the one lifted,
        // left where it was by the one slid from under it (nothing carries it), falls after the one lowered, and is tilted
        // with the one turned, as Unity's own are
        [UnityTest]
        public IEnumerator CollidersMovedByTheirTransformsMoveWhatRestsOnThemAsUnitysOwnDo()
        {
            string[] names = { "Lifted", "Slid", "Lowered", "Tilted" };
            var lifts = names.Select(n => Twins(n + "Lift")).ToArray();
            var crates = names.Select(n => Twins(n + "Crate")).ToArray();
            yield return Until(() => crates.All(c => Shown(c.simulated)), 30, "the match to show the crates");
            var lifters = lifts.Select(l => l.simulated.GetComponent<Yard2D.Lifter2D>()).ToArray();
            var own = lifts.Select(l => l.own.GetComponent<Yard2D.Lifting2D>()).ToArray();
            yield return Until(() => lifters.All(m => m.ticks > 70), 30, "the lifters' 70 ticks");
            yield return Until(() => own.All(m => m.steps > 70), 30, "Unity's lifters' 70 steps");
            foreach (var (simulated, unitys) in crates)
            {
                yield return Resting(simulated, 20, simulated.name);
                yield return Resting(unitys, 20, unitys.name);
            }
            Vector2 On(GameObject crate, GameObject lift) => crate.transform.position - lift.transform.position;
            Debug.Log($"[measured] colliders moved by their Transforms, Unity {Application.unityVersion}: " + string.Join("; ", names.Select((n, i) =>
                $"{n}: the lift at ({lifts[i].simulated.transform.position.x - 960 - 8 * i:F4}, {lifts[i].simulated.transform.position.y:F4}) turned {Turned(lifts[i].simulated):F3}, " +
                $"its crate ({On(crates[i].simulated, lifts[i].simulated).x:F4}, {On(crates[i].simulated, lifts[i].simulated).y:F4}) from it turned {Turned(crates[i].simulated):F3}; " +
                $"Unity's ({lifts[i].own.transform.position.x - 1000 - 8 * i:F4}, {lifts[i].own.transform.position.y:F4}) {Turned(lifts[i].own):F3}, " +
                $"({On(crates[i].own, lifts[i].own).x:F4}, {On(crates[i].own, lifts[i].own).y:F4}) {Turned(crates[i].own):F3}")));
            // Each lift where its code put it
            Assert.AreEqual(3f, lifts[0].simulated.transform.position.y, 1e-4f, "the lifted lift is a meter up");
            Assert.AreEqual(1f, lifts[1].simulated.transform.position.x - 968, 1e-3f, "the slid lift is a meter along");
            Assert.AreEqual(1.5f, lifts[2].simulated.transform.position.y, 1e-4f, "the lowered lift is half a meter down");
            Assert.AreEqual(10f, Turned(lifts[3].simulated), 1e-3f, "the tilted lift is turned 10 degrees");
            // ...and what rests on it as Unity's own: up within Unity's Default Contact Offset, the skin Unity gives a box
            // (1.5 cm here, unity/dev.purrnet.cheetah/Documentation~/physics2d.md), and along it to a centimeter, but for the crate lifted, which is
            // free to turn: Box2D pushes it out of the lift that moved into it a point at a time, so it tilts as it
            // rises and creeps along (0.098 for this meter at a meter a second), where Unity's goes straight up
            for (int i = 0; i < names.Length; i++)
            {
                var on = On(crates[i].simulated, lifts[i].simulated);
                var ownOn = On(crates[i].own, lifts[i].own);
                Assert.AreEqual(ownOn.x, on.x, i == 0 ? 0.12f : 0.01f, $"the {names[i]} crate is where Unity's is on its lift, along x");
                Assert.AreEqual(ownOn.y, on.y, 0.02f, $"...and up");
                Assert.AreEqual(Turned(crates[i].own), Turned(crates[i].simulated), 0.5f, $"...turned as Unity's");
            }
            Assert.AreEqual(0.5f, On(crates[0].simulated, lifts[0].simulated).y, 0.01f, "the lifted crate rests on its lift, a meter up");
            Assert.AreEqual(-1f, On(crates[1].simulated, lifts[1].simulated).x, 0.01f, "the slid lift's crate stayed where it was, a meter from its middle");
            Assert.AreEqual(0.5f, On(crates[2].simulated, lifts[2].simulated).y, 0.01f, "the lowered crate fell after its lift and rests on it");
            Assert.AreEqual(10f, Turned(crates[3].simulated), 0.5f, "the tilted crate is turned with its lift");
        }

        // Bodies their own code freezes along an axis or takes out of the physics (Freeze
        // Position and `simulated`), each beside its twin, which UnityOnlyPhysics keeps Unity's own and Pausing2D runs the
        // same way: what each says at two ticks is what Unity's says at the same steps. A body that falls is where Unity's
        // is but for what Box2D's four steps a tick fall less than Unity's one, 3/8 of g dt² a tick (both start each tick
        // at the same speed and end it at the same speed: v dt less g dt² 10/16 against less g dt²); its speeds are Unity's
        [UnityTest]
        public IEnumerator FrozenAndPausedBodiesGoAsUnitysOwnDo()
        {
            string[] names = { "Railed", "Held", "Paused", "Ghost" };
            var twins = names.Select(Twins).ToArray();
            yield return Until(() => twins.All(t => Shown(t.simulated)), 30, "the match to show the bodies");
            var pausers = twins.Select(t => t.simulated.GetComponent<Yard2D.Pauser2D>()).ToArray();
            var own = twins.Select(t => t.own.GetComponent<Yard2D.Pausing2D>()).ToArray();
            yield return Until(() => pausers.All(p => p.ticks > 52), 30, "the bodies' 52 ticks");
            yield return Until(() => own.All(p => p.steps > 52), 30, "Unity's bodies' 52 steps");
            Debug.Log($"[measured] frozen and paused bodies, Unity {Application.unityVersion}: " + string.Join("; ", names.Select((n, i) =>
                $"{n}: {pausers[i].at1:F4} going {pausers[i].going1:F4} simulated {pausers[i].simulated1} frozen {pausers[i].frozen1}, " +
                $"then {pausers[i].at2:F4} going {pausers[i].going2:F4} {pausers[i].simulated2} {pausers[i].frozen2}; Unity's {own[i].at1:F4} " +
                $"going {own[i].going1:F4} {own[i].simulated1} {own[i].frozen1}, then {own[i].at2:F4} going {own[i].going2:F4} {own[i].simulated2} {own[i].frozen2}")));
            // The ticks each has fallen by the two: Railed every tick but the first's; Held the nine before it's frozen
            // along y and the 19 after it's freed in its 31st; Paused none (no gravity); Ghost the 20 after it's put in
            float less = 0.375f * -Physics2D.gravity.y * TickSeconds * TickSeconds;
            int[,] fallen = { { 29, 49 }, { 9, 28 }, { 0, 0 }, { 0, 20 } };
            for (int i = 0; i < names.Length; i++)
            {
                var (mine, its) = (pausers[i], own[i]);
                Assert.AreEqual(its.simulated1, mine.simulated1, $"{names[i]}'s simulated, as Unity's");
                Assert.AreEqual(its.simulated2, mine.simulated2, $"...and later");
                Assert.AreEqual(its.frozen1, mine.frozen1, $"{names[i]}'s constraints, as Unity's");
                Assert.AreEqual(its.frozen2, mine.frozen2, $"...and later");
                AssertNear(its.going1, mine.going1, $"{names[i]}'s velocity, as Unity's");
                AssertNear(its.going2, mine.going2, $"...and later");
                // Where it is: as Unity's to the millimeter, but for what Box2D's steps fall less
                Assert.AreEqual(its.at1.x, mine.at1.x, 1e-3f, $"{names[i]} is where Unity's is (x)");
                Assert.AreEqual(its.at1.y + less * fallen[i, 0], mine.at1.y, 1e-3f, $"...(y), less what it fell less");
                Assert.AreEqual(its.at2.x, mine.at2.x, 1e-3f, $"...and later (x)");
                Assert.AreEqual(its.at2.y + less * fallen[i, 1], mine.at2.y, 1e-3f, $"...(y)");
            }
            // Railed goes nothing along x, sent along it; Held nothing along y while it's frozen there, and falls once
            // freed; Paused stays where it went out with the speed it was sent while out, and goes on with it; Ghost is
            // where it was until it's put in, and falls then
            Assert.AreEqual(0f, pausers[0].at2.x, 1e-4f, "Railed is where it started along x");
            Assert.AreEqual(0f, pausers[1].going1.y, 1e-4f, "Held goes nothing along y while it's frozen there");
            Assert.Less(pausers[1].going2.y, -3f, "...and falls once freed");
            // (ten ticks at (2, 1) before it went out, and ten at (0, 2) after it's back)
            var went = new Vector2(2, 1) * 10 * TickSeconds;
            AssertNear(went, pausers[2].at1, "Paused is where it went out");
            AssertNear(new Vector2(0, 2), pausers[2].going1, "...with the speed it was sent while out");
            AssertNear(went + new Vector2(0, 2) * 10 * TickSeconds, pausers[2].at2, "...and went on with it");
            Assert.IsFalse(pausers[3].simulated1, "Ghost is out of the physics");
            AssertNear(Vector2.zero, pausers[3].at1, "...where it was");
            Assert.Less(pausers[3].at2.y, -1f, "...and falls once its code puts it in");
        }

        // Bodies their own code sets apart from what they rest on, or makes heavier (unity-physics2d pieces 19 to 21:
        // Physics2D.IgnoreCollision, IgnoreLayerCollision, a Rigidbody2D's mass and inertia), each beside its twin, which
        // UnityOnlyPhysics keeps Unity's own and Setting2D runs the same way. Parted and Phased read that they're apart
        // from their floors, as Unity's do, and fall through them from the same step: as fast as Unity's, and as far but
        // for what Box2D's four steps a tick fall less (3/8 of g dt² a tick, FrozenAndPausedBodiesGoAsUnitysOwnDo) and the
        // two centimeters Unity's skin lifts a box at rest. Each reads the mass and inertia Unity's reads, from its first
        // tick (the build's for Box2D's, which has none yet), after its mass is set and after its inertia is; and a push
        // and a turn move it as they move Unity's, by the mass and inertia it has then
        [UnityTest]
        public IEnumerator BodiesSetApartAndWeighedGoAsUnitysOwnDo()
        {
            string[] names = { "Parted", "Phased", "Weighed", "Automatic" };
            var twins = names.Select(Twins).ToArray();
            yield return Until(() => twins.All(t => Shown(t.simulated)), 30, "the match to show the bodies");
            var setters = twins.Select(t => t.simulated.GetComponent<Yard2D.Setter2D>()).ToArray();
            var own = twins.Select(t => t.own.GetComponent<Yard2D.Setting2D>()).ToArray();
            yield return Until(() => setters.All(s => s.ticks > 31), 30, "the bodies' 31 ticks");
            yield return Until(() => own.All(s => s.steps > 31), 30, "Unity's bodies' 31 steps");
            Debug.Log($"[measured] bodies set apart and weighed, Unity {Application.unityVersion}: " + string.Join("; ", names.Select((n, i) =>
                $"{n}: apart {setters[i].apart}, at {setters[i].at:F4} going {setters[i].going:F4}, mass {setters[i].mass1:G9} {setters[i].mass2:G9} " +
                $"{setters[i].mass3:G9}, inertia {setters[i].inertia1:G9} {setters[i].inertia2:G9} {setters[i].inertia3:G9}, going {setters[i].going2:F4} " +
                $"spin {setters[i].spin3:F3}; Unity's apart {own[i].apart}, at {own[i].at:F4} going {own[i].going:F4}, mass {own[i].mass1:G9} " +
                $"{own[i].mass2:G9} {own[i].mass3:G9}, inertia {own[i].inertia1:G9} {own[i].inertia2:G9} {own[i].inertia3:G9}, going " +
                $"{own[i].going2:F4} spin {own[i].spin3:F3}")));
            // Twenty ticks each of the two has fallen, from its 10th
            float less = 0.375f * -Physics2D.gravity.y * TickSeconds * TickSeconds * 20;
            for (int i = 0; i < names.Length; i++)
            {
                var (mine, its) = (setters[i], own[i]);
                foreach (var (m, u, what) in new[] { (mine.mass1, its.mass1, "first mass"), (mine.inertia1, its.inertia1, "first inertia"),
                             (mine.mass2, its.mass2, "mass, its 11th"), (mine.inertia2, its.inertia2, "inertia, its 11th"),
                             (mine.mass3, its.mass3, "mass, its 21st"), (mine.inertia3, its.inertia3, "inertia, its 21st") })
                    Assert.AreEqual(u, m, Mathf.Abs(u) * 1e-5f, $"{names[i]}'s {what}, as Unity's");
                if (i >= 2)
                {
                    AssertNear(its.going2, mine.going2, $"{names[i]}'s velocity after its push, as Unity's");
                    Assert.AreEqual(its.spin3, mine.spin3, Mathf.Abs(its.spin3) * 1e-3f, $"{names[i]}'s spin after its turn, as Unity's");
                    continue;
                }
                // (a step after it's apart: a tick's fall, from rest on its floor)
                Assert.AreEqual(its.going2.y, mine.going2.y, 0.01f, $"{names[i]}'s velocity a step after it's apart, as Unity's");
                Assert.IsTrue(its.apart && mine.apart, $"{names[i]} reads it's apart from its floor, as Unity's does");
                Assert.AreEqual(its.going.y, mine.going.y, 0.05f, $"{names[i]} falls through its floor as fast as Unity's");
                Assert.AreEqual(its.at.x, mine.at.x, 1e-3f, $"{names[i]} is where Unity's is (x)");
                Assert.AreEqual(its.at.y + less, mine.at.y, 0.03f, $"...(y), less what it fell less");
                Assert.Less(mine.at.y, -1f, $"{names[i]} fell through its floor");
            }
            // Weighed weighs 4 from its push (8 / 4 = 2 m/s) and turns by 1 at 2 radians a second, 0.5 its inertia; Automatic
            // weighs its box (0.25 m² at 2 kg/m²) and turns as a quarter
            Assert.AreEqual(2f, setters[2].mass1, 1e-5f, "Weighed weighs its Mass at first");
            AssertNear(new Vector2(2, 0), setters[2].going2, "...and goes 2 m/s for a push of 8 once it weighs 4");
            Assert.AreEqual(0.5f, setters[3].mass1, 1e-5f, "Automatic weighs its box");
            Assert.AreEqual(4 * Mathf.Rad2Deg, setters[3].spin3, 0.5f, "...and turns at 4 radians a second for a turn of 1, of inertia 0.25");
        }

        // Bodies their own code makes a trigger or solid (Collider2D.isTrigger), each beside its twin, which UnityOnlyPhysics
        // keeps Unity's own and Phasing2D runs the same way: Sunk, at rest on its floor, made a trigger on its 10th tick;
        // Landed, a trigger falling to its floor, made solid on its 5th; and Risen, a trigger with no gravity half in its
        // floor, made solid and given gravity on its 6th. Each reads `isTrigger` before and after, and its collider's
        // friction and bounciness, as Unity's does; hears the 2D messages Unity's hears, as many, each a tick apart at
        // most (where Box2D's smaller fall crosses one, or its first step); and is where Unity's is, less what it fell
        // less (FrozenAndPausedBodiesGoAsUnitysOwnDo)
        [UnityTest]
        public IEnumerator CollidersMadeTriggersAndSolidGoAsUnitysOwnDo()
        {
            string[] names = { "Sunk", "Landed", "Risen" };
            var twins = names.Select(Twins).ToArray();
            yield return Until(() => twins.All(t => Shown(t.simulated)), 30, "the match to show the bodies");
            var phasers = twins.Select(t => t.simulated.GetComponent<Yard2D.Phaser2D>()).ToArray();
            var own = twins.Select(t => t.own.GetComponent<Yard2D.Phasing2D>()).ToArray();
            yield return Until(() => phasers.All(p => p.ticks > 51), 30, "the bodies' 51 ticks");
            yield return Until(() => own.All(p => p.steps > 51), 30, "Unity's bodies' 51 steps");
            Debug.Log($"[measured] colliders made triggers and solid, Unity {Application.unityVersion}: " + string.Join("; ", names.Select((n, i) =>
                $"{n}: trigger {phasers[i].before} then {phasers[i].after}, friction {phasers[i].friction:G9} bounciness {phasers[i].bounciness:G9}, " +
                $"touched {phasers[i].touches} (at {phasers[i].touchedAt}) parted {phasers[i].partings} (at {phasers[i].partedAt}) entered " +
                $"{phasers[i].entered} (at {phasers[i].enteredAt}) left {phasers[i].left} (at {phasers[i].leftAt}), at {phasers[i].at:F4}; Unity's " +
                $"trigger {own[i].before} then {own[i].after}, friction {own[i].friction:G9} bounciness {own[i].bounciness:G9}, touched {own[i].touches} " +
                $"(at {own[i].touchedAt}) parted {own[i].partings} (at {own[i].partedAt}) entered {own[i].entered} (at {own[i].enteredAt}) left " +
                $"{own[i].left} (at {own[i].leftAt}), at {own[i].at:F4}")));
            for (int i = 0; i < names.Length; i++)
            {
                var (mine, its) = (phasers[i], own[i]);
                Assert.AreEqual(its.before, mine.before, $"{names[i]} reads isTrigger before it's set as Unity's does");
                Assert.AreEqual(its.after, mine.after, $"...and after");
                Assert.AreEqual(its.friction, mine.friction, 1e-6f, $"{names[i]}'s collider's friction, as Unity's");
                Assert.AreEqual(its.bounciness, mine.bounciness, 1e-6f, $"{names[i]}'s collider's bounciness, as Unity's");
                foreach (var (m, u, what) in new[] { (mine.touches, its.touches, "collisions entered"), (mine.partings, its.partings, "collisions exited"),
                             (mine.entered, its.entered, "triggers entered"), (mine.left, its.left, "triggers exited") })
                    Assert.AreEqual(u, m, $"{names[i]}'s {what}, as Unity's");
                foreach (var (m, u, what) in new[] { (mine.touchedAt, its.touchedAt, "collision entered"), (mine.partedAt, its.partedAt, "collision exited"),
                             (mine.enteredAt, its.enteredAt, "trigger entered"), (mine.leftAt, its.leftAt, "trigger exited") })
                    Assert.AreEqual(u, m, 1, $"{names[i]}'s tick of the last {what}, as Unity's or one apart");
                // (a body that met its floor is settled a little sideways by each solver, as it is up and down: Unity's
                // Risen 0.005, the package's 0.02, measured; Sunk met none)
                Assert.AreEqual(its.at.x, mine.at.x, i == 0 ? 1e-3f : 0.03f, $"{names[i]} is where Unity's is (x)");
            }
            // Sunk fell 20 ticks by its 30th; Landed is at rest on its floor by its 50th, as far down as Unity's but for the two
            // centimeters Unity's skin lifts a box at rest
            float less = 0.375f * -Physics2D.gravity.y * TickSeconds * TickSeconds * 20;
            Assert.AreEqual(own[0].at.y + less, phasers[0].at.y, 0.03f, "Sunk is where Unity's is (y), less what it fell less");
            Assert.AreEqual(own[1].at.y, phasers[1].at.y, 0.03f, "Landed rests where Unity's does (y)");
            Assert.AreEqual(own[2].at.y, phasers[2].at.y, 0.03f, "Risen is pushed out onto its floor as Unity's is (y)");
            Assert.IsTrue(phasers[2].before && !phasers[2].after && phasers[2].entered == 1, "Risen was a trigger its floor was in, made solid");
            Assert.IsTrue(!phasers[0].before && phasers[0].after && phasers[0].left == 1, "Sunk was made a trigger and fell through its floor");
            Assert.IsTrue(phasers[1].before && !phasers[1].after && phasers[1].touches == 1, "Landed was made solid and landed");
            Assert.AreEqual(0.1f, phasers[0].friction, 1e-6f, "Sunk's collider reads its slippery material's friction");
            Assert.AreEqual(0.4f, phasers[1].friction, 1e-6f, "Landed's reads Unity's default");
        }

        // A collider's material and offset set by its object's own code go as Unity's own do: a box given the slippery
        // material the Inspector set in a field, or one its code makes with a friction of 1, and pushed along, reads them
        // back and slides as far as Unity's does on each, the further on ice; a box that crouches (its collider's offset
        // 0.6 down) goes under a bar as Unity's does, its center of mass following its shape, and one that stands stops at
        // the bar (Skater2D and Croucher2D, beside their twins Skating2D and Crouching2D). What Unity's own material keeps
        // of a friction and a bounciness it can't use is measured and said (the simulation's holds 0 for NaN and a negative
        // number, and a million for more)
        [UnityTest]
        public IEnumerator MaterialsAndOffsetsSetFromCodeGoAsUnitysOwnDo()
        {
            string[] skaterNames = { "SkaterIce", "SkaterRubber" }, croucherNames = { "Croucher", "Stander" };
            var skaterTwins = skaterNames.Select(Twins).ToArray();
            var croucherTwins = croucherNames.Select(Twins).ToArray();
            yield return Until(() => skaterTwins.Concat(croucherTwins).All(t => Shown(t.simulated)), 30, "the match to show the bodies");
            var skaters = skaterTwins.Select(t => t.simulated.GetComponent<Yard2D.Skater2D>()).ToArray();
            var skating = skaterTwins.Select(t => t.own.GetComponent<Yard2D.Skating2D>()).ToArray();
            var crouchers = croucherTwins.Select(t => t.simulated.GetComponent<Yard2D.Croucher2D>()).ToArray();
            var crouching = croucherTwins.Select(t => t.own.GetComponent<Yard2D.Crouching2D>()).ToArray();
            yield return Until(() => skaters.All(s => s.ticks > 91) && crouchers.All(c => c.ticks > 61), 30, "the bodies' 91 ticks");
            yield return Until(() => skating.All(s => s.steps > 91) && crouching.All(c => c.steps > 61), 30, "Unity's bodies' 91 steps");
            // Unity says a NaN or an infinity is no friction or bounciness, and keeps what the material had (it names the
            // material, which has no name here, and Unity 7 gives its ID)
            foreach (var (member, value) in new[] { ("friction", "NaN"), ("bounciness", "Infinity"), ("bounciness", "NaN") })
                LogAssert.Expect(LogType.Error, new System.Text.RegularExpressions.Regex($@"^PhysicsMaterial2D\.{member} assign attempt for '\d*' is not valid\. Input {member} is \{{ {value} \}}\.$"));
            var odd = new PhysicsMaterial2D { friction = float.NaN, bounciness = -1 };
            var huge = new PhysicsMaterial2D { friction = 1e9f, bounciness = float.PositiveInfinity };
            var below = new PhysicsMaterial2D { friction = -1, bounciness = float.NaN };
            Debug.Log($"[measured] materials and offsets from code, Unity {Application.unityVersion}: " +
                      string.Join("; ", skaterNames.Select((n, i) => $"{n}: friction {skaters[i].friction:G9} bounciness {skaters[i].bounciness:G9} went " +
                          $"{skaters[i].went:F4}; Unity's friction {skating[i].friction:G9} bounciness {skating[i].bounciness:G9} went {skating[i].went:F4}")) + "; " +
                      string.Join("; ", croucherNames.Select((n, i) => $"{n}: offset {crouchers[i].offset:F4} center {crouchers[i].center:F4} went " +
                          $"{crouchers[i].went:F4}; Unity's offset {crouching[i].offset:F4} center {crouching[i].center:F4} went {crouching[i].went:F4}")) +
                      $"; Unity's material of friction NaN and bounciness -1 keeps {odd.friction:G9}, {odd.bounciness:G9}; of 1e9 and infinity " +
                      $"{huge.friction:G9}, {huge.bounciness:G9}; of -1 and NaN {below.friction:G9}, {below.bounciness:G9}");
            Object.Destroy(odd);
            Object.Destroy(huge);
            Object.Destroy(below);
            for (int i = 0; i < skaterNames.Length; i++)
            {
                var (mine, its) = (skaters[i], skating[i]);
                Assert.AreEqual(its.friction, mine.friction, 1e-6f, $"{skaterNames[i]}'s collider reads its new material's friction, as Unity's");
                Assert.AreEqual(its.bounciness, mine.bounciness, 1e-6f, $"...and its bounciness");
                Assert.AreEqual(its.went.x, mine.went.x, 0.05f, $"{skaterNames[i]} slid as far as Unity's");
                Assert.AreEqual(its.went.y, mine.went.y, 0.03f, $"...and stayed on its floor as Unity's");
            }
            Assert.AreEqual(0.1f, skaters[0].friction, 1e-6f, "SkaterIce's collider reads the slippery material the Inspector set");
            Assert.AreEqual(1f, skaters[1].friction, 1e-6f, "SkaterRubber's reads the one its code made");
            Assert.Greater(skaters[0].went.x, skaters[1].went.x + 1, "the box on ice slid further than the one on rubber");
            for (int i = 0; i < croucherNames.Length; i++)
            {
                var (mine, its) = (crouchers[i], crouching[i]);
                Assert.AreEqual(its.offset.x, mine.offset.x, 1e-6f, $"{croucherNames[i]}'s collider reads its offset as Unity's (x)");
                Assert.AreEqual(its.offset.y, mine.offset.y, 1e-6f, $"...(y)");
                Assert.AreEqual(its.center.x, mine.center.x, 1e-4f, $"{croucherNames[i]}'s center of mass is where Unity's is (x)");
                Assert.AreEqual(its.center.y, mine.center.y, 1e-4f, $"...(y)");
                Assert.AreEqual(its.went.x, mine.went.x, 0.05f, $"{croucherNames[i]} went as far as Unity's");
            }
            Assert.AreEqual(-0.6f, crouchers[0].center.y, 1e-4f, "Croucher's center of mass followed its shape down");
            Assert.Greater(crouchers[0].went.x, 5.5f, "Croucher went under its bar");
            Assert.Less(crouchers[1].went.x, 4.1f, "Stander stopped at its bar");
        }

        // ContactFilter2D keeps what Unity's keeps: a crate at rest asks IsTouching and GetContacts of its body, its
        // collider and Physics2D with filters by normal (the ground filter the Inspector gave it, which the build bakes),
        // by trigger and by layer; a kinematic box casts with filters by trigger, by layer (the tutorial's, the layers its
        // own meets, which pass the Ledge wall by) and by the hits' normals; each beside its twin, which Unity's own physics
        // answers (Sifting2D)
        [UnityTest]
        public IEnumerator ContactFiltersKeepWhatUnitysKeep()
        {
            string[] names = { "SiftCrate", "SiftMover" };
            var twins = names.Select(Twins).ToArray();
            yield return Until(() => twins.All(t => Shown(t.simulated)), 30, "the match to show the bodies");
            var mine = twins.Select(t => t.simulated.GetComponent<Yard2D.Sifter2D>()).ToArray();
            var its = twins.Select(t => t.own.GetComponent<Yard2D.Sifting2D>()).ToArray();
            yield return Until(() => mine.All(s => s.ticks > 5) && its.All(s => s.ticks > 5), 30, "the 5th tick's questions");
            string said(Yard2D.Sifter2D s) =>
                $"grounded {s.grounded} walled {s.walled} roofed {s.roofed} wet {s.wet} dry {s.dry} nine {s.onNine} wetUp {s.wetUp} floorGround {s.floorGround} " +
                $"wallGround {s.wallGround} statics {s.statics} points {s.groundPoints}/{s.allPoints}/{s.floorPoints} colliders {s.allColliders}/{s.solidColliders} " +
                $"filtering {s.groundFilters}/{s.everythingFilters} kept {s.upKept}/{s.downKept}/{s.angleKept} angles {s.angles:x}; casts {s.everything} tutorial " +
                $"{s.tutorial} solids {s.solids} nines {s.nines} ({s.nineDistance:F4}) rightward {s.rightward} leftward {s.leftward} rays {s.rays}; overlaps " +
                $"{s.overlapAll}/{s.overlapList}/{s.overlapSolid}/{s.overlapNine}/{s.overlapOne}/{s.bodyOverlap}/{s.physicsOverlap}";
            string saidUnitys(Yard2D.Sifting2D s) =>
                $"grounded {s.grounded} walled {s.walled} roofed {s.roofed} wet {s.wet} dry {s.dry} nine {s.onNine} wetUp {s.wetUp} floorGround {s.floorGround} " +
                $"wallGround {s.wallGround} statics {s.statics} points {s.groundPoints}/{s.allPoints}/{s.floorPoints} colliders {s.allColliders}/{s.solidColliders} " +
                $"filtering {s.groundFilters}/{s.everythingFilters} kept {s.upKept}/{s.downKept}/{s.angleKept} angles {s.angles:x}; casts {s.everything} tutorial " +
                $"{s.tutorial} solids {s.solids} nines {s.nines} ({s.nineDistance:F4}) rightward {s.rightward} leftward {s.leftward} rays {s.rays}; overlaps " +
                $"{s.overlapAll}/{s.overlapList}/{s.overlapSolid}/{s.overlapNine}/{s.overlapOne}/{s.bodyOverlap}/{s.physicsOverlap}";
            Debug.Log($"[measured] contact filters, Unity {Application.unityVersion}: " + string.Join("; ", names.Select((n, i) => $"{n}: {said(mine[i])}; Unity's {saidUnitys(its[i])}")));
            for (int i = 0; i < names.Length; i++)
            {
                var (m, u) = (mine[i], its[i]);
                foreach (var (a, b, what) in new[] { (m.grounded, u.grounded, "grounded"), (m.walled, u.walled, "against the wall"), (m.roofed, u.roofed, "under a roof"),
                             (m.wet, u.wet, "in the water"), (m.dry, u.dry, "in the water with no triggers"), (m.onNine, u.onNine, "on layer 9"),
                             (m.wetUp, u.wetUp, "in the water by a normal"), (m.floorGround, u.floorGround, "the floor ground"), (m.wallGround, u.wallGround, "the wall ground"),
                             (m.statics, u.statics, "Physics2D's"), (m.groundFilters, u.groundFilters, "the ground filter filtering"),
                             (m.everythingFilters, u.everythingFilters, "NoFilter filtering"), (m.upKept, u.upKept, "up kept"), (m.downKept, u.downKept, "down kept"),
                             (m.angleKept, u.angleKept, "100 degrees kept") })
                    Assert.AreEqual(b, a, $"{names[i]}: {what}, as Unity's");
                foreach (var (a, b, what) in new[] { (m.groundPoints, u.groundPoints, "ground points"), (m.allPoints, u.allPoints, "all points"),
                             (m.floorPoints, u.floorPoints, "the floor's points"), (m.allColliders, u.allColliders, "all colliders"),
                             (m.solidColliders, u.solidColliders, "solid colliders"), (m.angles, u.angles, "the normals a range the other way round keeps"),
                             (m.everything, u.everything, "a cast with no filter"), (m.tutorial, u.tutorial, "the tutorial's cast"), (m.solids, u.solids, "a cast with no triggers"),
                             (m.nines, u.nines, "a cast of layer 9"), (m.rightward, u.rightward, "a cast of normals between -45 and 45"),
                             (m.leftward, u.leftward, "...and outside them"), (m.rays, u.rays, "a collider's ray"),
                             (m.overlapAll, u.overlapAll, "what overlaps it"), (m.overlapList, u.overlapList, "...with no filter"),
                             (m.overlapSolid, u.overlapSolid, "...with no triggers"), (m.overlapNine, u.overlapNine, "...on layer 9"),
                             (m.overlapOne, u.overlapOne, "...into an array of one"), (m.bodyOverlap, u.bodyOverlap, "...of the body"),
                             (m.physicsOverlap, u.physicsOverlap, "Physics2D.OverlapCollider") })
                    Assert.AreEqual(b, a, $"{names[i]}: {what}, as Unity's");
                Assert.AreEqual(u.nineDistance, m.nineDistance, 0.02f, $"{names[i]}: how far the wall on layer 9 is, as Unity's");
            }
            Assert.IsTrue(mine[0].grounded && mine[0].walled && !mine[0].roofed && mine[0].wet && !mine[0].dry, "the crate's questions answer something");
            Assert.IsTrue(mine[0].overlapAll > mine[0].overlapSolid && mine[0].overlapSolid > 0, "the crate's overlaps answer something");
            Assert.IsTrue(mine[1].everything > mine[1].tutorial && mine[1].tutorial > 0, "the tutorial's filter passes the Ledge wall by");
        }

        static void AssertNear(Vector2 expected, Vector2 actual, string what)
        {
            Assert.AreEqual(expected.x, actual.x, 1e-3f, what + " (x)");
            Assert.AreEqual(expected.y, actual.y, 1e-3f, what + " (y)");
        }

        // The mirror Off, as the runner has it unless it's set: the 2D colliders of what the match moves are off for
        // Unity's 2D physics (the ball's, the crate's), and those with no body, which are scenery, are as the scene has
        // them (the floor's). What UnityOnlyPhysics keeps is left alone. So a plain ray down onto the ball passes it
        // and meets the floor
        [UnityTest]
        public IEnumerator TheMirrorOffTurnsABodysCollidersOffAndLeavesScenerys()
        {
            Assert.AreEqual(PhysicsMirror.Off, runner.physicsMirror, "the runner's mirror is Off unless it's set");
            Assert.IsFalse(ball.GetComponent<CircleCollider2D>().enabled, "the ball has a PurrRigidbody2D: its collider is off for Unity's physics");
            Assert.IsFalse(crate.GetComponent<BoxCollider2D>().enabled, "...and the crate's");
            Assert.IsTrue(floor.GetComponent<BoxCollider2D>().enabled, "the floor has no body: scenery, the match's and Unity's both");
            Assert.IsTrue(unityBall.GetComponent<CircleCollider2D>().enabled, "what UnityOnlyPhysics keeps is Unity's, and left alone");
            Assert.AreEqual(RigidbodyType2D.Dynamic, unityBall.GetComponent<Rigidbody2D>().bodyType);
            yield return Resting(ball, 20, "the ball");
            var hit = Physics2D.Raycast(new Vector2(0, 50), Vector2.down, 100);
            Assert.AreSame(floor.GetComponent<BoxCollider2D>(), hit.collider, "the ray passes the ball, which Unity's physics doesn't see, and meets the floor");
            Assert.AreEqual(0f, hit.point.y, 1e-4f);
        }

        // A Rigidbody2D of the project's own that a script makes while the game runs (debris, with no UnityOnlyPhysics
        // and no entity) falls by Unity's 2D physics, which steps as the project has it, onto the match's scenery, the
        // mirror Off: a box beside the ball rests on the floor, and one dropped onto the resting ball passes through
        // it, which Unity's physics doesn't see, to the floor as well
        [UnityTest]
        public IEnumerator AUnityRigidbody2DOfTheProjectsOwnFallsOntoTheMatchsScenery()
        {
            Assert.AreEqual(PhysicsMirror.Off, runner.physicsMirror);
            yield return Resting(ball, 20, "the ball");
            Assert.AreEqual(0.5f, ball.transform.position.y, 0.01f, "the ball rests on the floor");
            var made = new List<GameObject>();
            try
            {
                foreach (var (name, at) in new[] { ("Debris", new Vector2(3, 4)), ("DebrisOverTheBall", new Vector2(0, 4)) })
                {
                    var debris = new GameObject(name);
                    debris.transform.position = at;
                    debris.AddComponent<BoxCollider2D>();
                    debris.AddComponent<Rigidbody2D>();
                    made.Add(debris);
                }
                foreach (var debris in made)
                {
                    yield return Resting(debris, 20, debris.name);
                    Assert.AreEqual(0.5f, debris.transform.position.y, 0.03f, $"{debris.name}, a box a meter high, rests with its center half a meter above the floor");
                    Assert.AreEqual(RigidbodyType2D.Dynamic, debris.GetComponent<Rigidbody2D>().bodyType, "the runner leaves a Rigidbody2D of Unity's own as it is");
                }
                Assert.AreEqual(0.5f, ball.transform.position.y, 0.01f, "the match's ball is where it was: Unity's body touched nothing of it");
                Assert.AreEqual(0f, ball.transform.position.x, 1e-3f);
            }
            finally
            {
                foreach (var debris in made) Object.Destroy(debris);
            }
        }

        // Unity's 2D physics steps as the project has it, the game running or not: the runner never sets its mode.
        // Whether Unity syncs moved colliders as it's asked is the mirror's WhenAsked alone, and comes back as the
        // project had it once the game ends
        [UnityTest]
        public IEnumerator Unitys2DPhysicsStepsAsTheProjectHasIt()
        {
            Assert.AreEqual(SimulationMode2D.FixedUpdate, modeBefore, "the project's own 2D physics steps by itself (ProjectSettings/Physics2DSettings.asset)");
            Assert.AreEqual(modeBefore, Physics2D.simulationMode, "...and still does while the game runs");
            Assert.AreEqual(PhysicsMirror.Off, runner.physicsMirror, "the runner's mirror is Off unless it's set");
#pragma warning disable CS0618
            Assert.AreEqual(syncBefore, Physics2D.autoSyncTransforms, "Off asks nothing of Unity's 2D physics");
            yield return StartWith(PhysicsMirror.WhenAsked, true);
            yield return null;
            Assert.AreEqual(modeBefore, Physics2D.simulationMode, "the mirror on, Unity's 2D physics still steps as the project has it");
            Assert.IsTrue(Physics2D.autoSyncTransforms, "the mirror is WhenAsked: Unity syncs moved colliders as a query asks");
            Object.Destroy(runner.gameObject);
            yield return null;
            Assert.AreEqual(modeBefore, Physics2D.simulationMode);
            Assert.AreEqual(syncBefore, Physics2D.autoSyncTransforms);
#pragma warning restore CS0618
        }
    }
}
