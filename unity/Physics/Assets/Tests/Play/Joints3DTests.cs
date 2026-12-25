// The Joints3D scene, played in Unity (Assets/Editor/Joints3DSetup.cs makes it): a ball on
// each of the package's five 3D joints, each beside its twin on Unity's own joint, kept Unity's. Plain C# reads what the
// match alone knows of each joint through its component, as a HUD reads Unity's: PurrHingeJoint.angle and velocity,
// PurrJoint.currentForce and currentTorque. Each is held to what Unity's own twin reads, within the tolerances each
// test says, and each logs what both read as `[measured]` lines. The scene is not in Build Settings (the match starts in
// the Physics scene), so it is opened by its path: these are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Diagnostics;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Debug = UnityEngine.Debug;
using Object = UnityEngine.Object;

namespace Yard.Tests
{
    public class Joints3DTests
    {
        const string Scene = "Assets/Scenes/Joints3D.unity";
        static readonly string[] Hanging = { "Hinged", "Welded", "Sprung", "Charactered", "Configured" };

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("Swing"), "the Joints3D scene has the Swing (Assets/Editor/Joints3DSetup.cs)");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown("Swing") && Array.TrueForAll(Hanging, Shown), 30, "the match to show the swing and the hanging balls");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static bool Shown(string name) => GameObject.Find(name).TryGetComponent<PurrEntity>(out var view) && view.showing;

        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        // The Swing swings from 45 degrees through the bottom up to as high on the other side, about its hinge's z, and
        // its twin on Unity's HingeJoint the same. Over three seconds, its PurrHingeJoint's angle (from where it started,
        // as Unity's) reaches as far as its twin's, within 3 degrees, the same way round; its velocity as fast, within
        // 5 percent; and the first time it is fast (past 50 degrees a second, on its way down) it turns the way its
        // twin's does, the way its angle goes
        [UnityTest]
        public IEnumerator PlainCodeReadsAPurrHingeJointsAngleAndVelocityAsUnitysOwn()
        {
            var hinge = GameObject.Find("Swing").GetComponent<PurrHingeJoint>();
            var twin = GameObject.Find("UnitySwing").GetComponent<HingeJoint>();
            float farthest = 0, twinFarthest = 0, fastest = 0, twinFastest = 0, firstFast = 0, twinFirstFast = 0;
            var started = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - started < 3)
            {
                yield return null;
                if (Mathf.Abs(hinge.angle) > Mathf.Abs(farthest)) farthest = hinge.angle;
                if (Mathf.Abs(twin.angle) > Mathf.Abs(twinFarthest)) twinFarthest = twin.angle;
                if (Mathf.Abs(hinge.velocity) > Mathf.Abs(fastest)) fastest = hinge.velocity;
                if (Mathf.Abs(twin.velocity) > Mathf.Abs(twinFastest)) twinFastest = twin.velocity;
                if (firstFast == 0 && Mathf.Abs(hinge.velocity) > 50) firstFast = hinge.velocity;
                if (twinFirstFast == 0 && Mathf.Abs(twin.velocity) > 50) twinFirstFast = twin.velocity;
            }
            Debug.Log($"[measured] Joints3D Swing: the farthest angle {farthest:F2} degrees, Unity's twin {twinFarthest:F2}; the fastest velocity {Mathf.Abs(fastest):F1} degrees a second, "
                      + $"the twin {Mathf.Abs(twinFastest):F1}; the first past 50 {firstFast:F1}, the twin's {twinFirstFast:F1}");
            Assert.Greater(Mathf.Abs(twinFarthest), 45f, "Unity's twin swings past the bottom");
            Assert.AreEqual(twinFarthest, farthest, 3f, "PurrHingeJoint.angle reaches as far as Unity's HingeJoint.angle, the same way round");
            Assert.AreEqual(Mathf.Abs(twinFastest), Mathf.Abs(fastest), Mathf.Abs(twinFastest) * 0.05f, "PurrHingeJoint.velocity is as fast as Unity's");
            Assert.AreEqual(Mathf.Sign(twinFirstFast), Mathf.Sign(firstFast), "...and turns the same way round as it swings down");
            Assert.AreEqual(Mathf.Sign(farthest), Mathf.Sign(firstFast), "...the way its angle goes");
        }

        // Each hanging ball, once at rest under its joint to the world, is held up by its joint against its weight (a
        // kilogram under the project's gravity of 12): its joint's currentForce is as long as its twin's, within 5
        // percent, and its currentTorque near none, as the twin's
        [UnityTest]
        public IEnumerator PlainCodeReadsEachPurrJointsForceAsUnitysOwn()
        {
            // At rest: damped, after five seconds
            var started = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - started < 5) yield return null;
            var failed = new System.Collections.Generic.List<string>();
            foreach (var name in Hanging)
            {
                var joint = GameObject.Find(name).GetComponent<PurrJoint>();
                var twin = GameObject.Find("Unity" + name).GetComponent<Joint>();
                var force = joint.currentForce;
                var torque = joint.currentTorque;
                Debug.Log($"[measured] Joints3D {name}: currentForce {force} ({force.magnitude:F3} N), Unity's twin {twin.currentForce} ({twin.currentForce.magnitude:F3} N); "
                          + $"currentTorque {torque} ({torque.magnitude:F4} N m), the twin {twin.currentTorque} ({twin.currentTorque.magnitude:F4} N m)");
                if (Mathf.Abs(force.magnitude - twin.currentForce.magnitude) > twin.currentForce.magnitude * 0.05f)
                    failed.Add($"{name}'s currentForce is {force.magnitude} N, Unity's twin's {twin.currentForce.magnitude} N");
                if (torque.magnitude > 0.05f + twin.currentTorque.magnitude)
                    failed.Add($"{name}'s currentTorque is {torque.magnitude} N m, Unity's twin's {twin.currentTorque.magnitude} N m");
            }
            Assert.IsEmpty(failed, string.Join("\n", failed));
        }

        // What a read costs plain C#, in Play Mode: 10,000 of each, the least of five rounds, logged
        [UnityTest]
        public IEnumerator AReadOfAPurrJointCostsLittle()
        {
            yield return null;
            var hinge = GameObject.Find("Swing").GetComponent<PurrHingeJoint>();
            var welded = GameObject.Find("Welded").GetComponent<PurrFixedJoint>();
            var configured = GameObject.Find("Configured").GetComponent<PurrConfigurableJoint>();
            var twin = GameObject.Find("UnitySwing").GetComponent<HingeJoint>();
            double Least(Func<float> read)
            {
                var least = double.MaxValue;
                var sum = 0f;
                for (var round = 0; round < 5; round++)
                {
                    var clock = Stopwatch.StartNew();
                    for (var i = 0; i < 10000; i++) sum += read();
                    least = System.Math.Min(least, clock.Elapsed.TotalMilliseconds * 1000 / 10000);
                }
                Assert.IsFalse(float.IsNaN(sum));
                return least;
            }
            var angle = Least(() => hinge.angle);
            var force = Least(() => welded.currentForce.y);
            var configuredForce = Least(() => configured.currentForce.y);
            var unitys = Least(() => twin.angle);
            var body = hinge.GetComponent<PurrRigidbody>();
            var bodys = Least(() => body.linearVelocity.y);
            Debug.Log($"[measured] Joints3D a read, the least of 5 rounds of 10,000: PurrHingeJoint.angle {angle:F3} us, PurrFixedJoint.currentForce {force:F3} us, "
                      + $"PurrConfigurableJoint.currentForce {configuredForce:F3} us; PurrRigidbody.linearVelocity {bodys:F3} us; Unity's HingeJoint.angle {unitys:F3} us");
        }
    }
}
#endif
