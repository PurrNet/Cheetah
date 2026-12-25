// The Wheels scene, played in Unity (Assets/Editor/WheelsSetup.cs makes it): cars a
// Unity project has, made the match's by Make Bodies Simulated, each beside its twin on Unity's own WheelColliders. How a
// car stands and drives is held to its twin, within what each test says; plain C# reads each wheel through its
// PurrWheelCollider as a HUD reads Unity's; and each Wheel Mesh is where the wheel is. Each logs what both read as
// `[measured]` lines. The scene is not in Build Settings (the match starts in the Physics scene), so it is opened by its
// path: these are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.Text.RegularExpressions;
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
    public class WheelsTests
    {
        const string Scene = "Assets/Scenes/Wheels.unity";
        static readonly string[] Names = { "FrontLeft", "FrontRight", "RearLeft", "RearRight" };

        PurrRunner runner;
        Driver driver;
        UnityDriver twin;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("Car"), "the Wheels scene has the Car (Assets/Editor/WheelsSetup.cs)");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            driver = GameObject.Find("Car").GetComponent<Driver>();
            twin = GameObject.Find("UnityCar").GetComponent<UnityDriver>();
            yield return Until(() => Shown("Car") && Shown("Big") && driver.steps > 0, 30, "the match to show the two cars");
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

        static T Wheel<T>(string car, string name) where T : Component => GameObject.Find(car).transform.Find("Wheels/" + name).GetComponent<T>();
        static Transform Mesh(string car, string name) => GameObject.Find(car).transform.Find("Meshes/" + name + "Mesh");

        static void Near(Vector3 wanted, Vector3 got, float within, string what) =>
            Assert.Less((wanted - got).magnitude, within, $"{what}: {got:F4}, where {wanted:F4} was expected");

        // The wheel's mesh is where the wheel is, on the car as the frame shows it, with the turn it had on the car
        static void MeshIsOnTheWheel(string car, string name, string when)
        {
            Wheel<PurrWheelCollider>(car, name).GetWorldPose(out var at, out var turned);
            var mesh = Mesh(car, name);
            Near(at, mesh.position, 1e-3f, $"{car}'s {name}Mesh, {when}");
            Assert.Less(Quaternion.Angle(turned * Quaternion.Euler(0, name.EndsWith("Right") ? 180 : 0, 0), mesh.rotation), 0.1f, $"{car}'s {name}Mesh is turned as its wheel, {when}");
        }

        // Before it's driven, each car stands on its suspension as its twin does: its body as high, each wheel as far up
        // and with as much of the car on it, on the floor. What a wheel at rest is said to push with is its share of the
        // weight (Unity's own is said less: its step takes gravity out first)
        [UnityTest]
        public IEnumerator ACarStandsAsItsTwinOnUnitysWheelsDoes()
        {
            yield return Until(() => driver.steps > Course.Rests - 20 && twin.steps > Course.Rests - 20, 30, "both cars to stand");
            Assert.Less(driver.steps, Course.Rests, "nothing drives it yet");
            foreach (var car in new[] { "Car", "Big" })
            {
                float high = GameObject.Find(car).transform.position.y, twinHigh = GameObject.Find("Unity" + car).transform.position.y;
                Debug.Log($"[measured] Wheels {car} stands {high:F4} m up, Unity's twin {twinHigh:F4}");
                Assert.AreEqual(twinHigh, high, 0.01f, $"{car} stands as high as its twin");
                float carried = 0;
                foreach (var name in Names)
                {
                    var wheel = Wheel<PurrWheelCollider>(car, name);
                    var other = Wheel<WheelCollider>("Unity" + car, name);
                    Assert.IsTrue(wheel.isGrounded && wheel.GetGroundHit(out _), $"{car}'s {name} is on the floor");
                    wheel.GetGroundHit(out var hit);
                    other.GetGroundHit(out var its);
                    Debug.Log($"[measured] Wheels {car} {name}: sprung mass {wheel.sprungMass:F2} kg, the twin {other.sprungMass:F2}; force {hit.force:F1} N, the twin {its.force:F1}");
                    Assert.AreEqual(other.sprungMass, wheel.sprungMass, other.sprungMass * 0.01f, $"{car}'s {name} holds as much as its twin");
                    Assert.AreSame(GameObject.Find("Floor").GetComponent<Collider>(), hit.collider, "...and says which collider it's on");
                    Assert.AreEqual(0, hit.point.y, 0.01f, "...whose top is where it touches");
                    Near(Vector3.up, hit.normal, 0.01f, "...pointing up");
                    Near(Vector3.forward, hit.forwardDir, 0.02f, "the wheel rolls along z");
                    Near(Vector3.right, hit.sidewaysDir, 0.02f, "...and slides along x");
                    carried += hit.force;
                    wheel.GetWorldPose(out var at, out _);
                    other.GetWorldPose(out var itsAt, out _);
                    Near(itsAt - Vector3.right * (GameObject.Find("Unity" + car).transform.position.x - GameObject.Find(car).transform.position.x), at, 0.015f, $"{car}'s {name} is as far up its suspension as its twin");
                    MeshIsOnTheWheel(car, name, "standing");
                    // What the Inspector has, read back in the object's own size
                    Assert.AreEqual(0.4f, wheel.radius, 1e-4f, "its radius is the object's");
                    Assert.AreEqual(0.3f, wheel.suspensionDistance, 1e-4f);
                    Assert.AreEqual(0.1f, wheel.forceAppPointDistance, 1e-4f);
                    Near(Vector3.zero, wheel.center, 1e-3f, "its center is on its object");
                    Assert.AreEqual(25f, wheel.mass);
                    Assert.AreEqual(35000f, wheel.suspensionSpring.spring);
                    Assert.AreEqual(1f, wheel.forwardFriction.stiffness);
                    Assert.AreEqual(0.4f, wheel.forwardFriction.extremumSlip);
                    Assert.AreEqual(0.75f, wheel.sidewaysFriction.asymptoteValue);
                    Assert.IsTrue(wheel.enabled);
                    Assert.AreSame(GameObject.Find(car).GetComponent<PurrRigidbody>(), wheel.attachedRigidbody);
                }
                Assert.AreEqual(1500 * 12, carried, 1500 * 12 * 0.02f, $"{car}'s wheels carry its weight");
            }
        }

        // Driven on the same course, gas, a turn and the brakes, the car comes to where its twin comes to, as fast on the
        // way; and its wheels' meshes stay on the wheels, one placed by hand in a [View] where the Wheel Mesh is
        [UnityTest]
        public IEnumerator ADrivenCarGoesWhereItsTwinOnUnitysWheelsGoes()
        {
            var body = driver.GetComponent<PurrRigidbody>();
            var other = twin.GetComponent<Rigidbody>();
            Vector3 from = driver.transform.position, twinFrom = twin.transform.position;
            float fastest = 0, twinFastest = 0, spun = 0, twinSpun = 0, steered = 0;
            int turning = 0, straight = 0;
            var started = Time.realtimeSinceStartup;
            while (driver.steps < Course.Brakes + 200 || twin.steps < Course.Brakes + 200)
            {
                Assert.Less(Time.realtimeSinceStartup - started, 60, "the course ends");
                yield return null;
                fastest = Mathf.Max(fastest, body.linearVelocity.magnitude);
                twinFastest = Mathf.Max(twinFastest, other.linearVelocity.magnitude);
                spun = Mathf.Max(spun, driver.rearLeft.rpm);
                twinSpun = Mathf.Max(twinSpun, twin.rearLeft.rpm);
                steered = Mathf.Max(steered, driver.frontLeft.steerAngle);
                // Plain C# reads which wheel and which body the match's fields name this frame, not what the Inspector had
                if (driver.outer == null)
                {
                    straight++;
                    Assert.IsTrue(driver.holds == null, "no wheel is the outer one, so none holds a body");
                }
                else
                {
                    turning++;
                    Assert.AreSame(Wheel<PurrWheelCollider>("Car", "FrontLeft"), driver.outer, "the outer wheel of a turn to the right");
                    Assert.AreSame(body, driver.holds, "the body it holds up");
                }
                foreach (var name in Names) MeshIsOnTheWheel("Car", name, $"at step {driver.steps}");
                Near(Mesh("Car", "FrontLeft").position, driver.byHand.position, 1e-3f, "the mesh a [View] places by hand is where the Wheel Mesh is");
            }
            Vector3 went = driver.transform.position - from, twinWent = twin.transform.position - twinFrom;
            float faces = driver.transform.eulerAngles.y, twinFaces = twin.transform.eulerAngles.y;
            Debug.Log($"[measured] Wheels Car went {went:F3}, Unity's twin {twinWent:F3}; it faces {faces:F2} degrees, the twin {twinFaces:F2}; the fastest {fastest:F3} m/s, the twin {twinFastest:F3}; "
                      + $"a rear wheel's most {spun:F1} rpm, the twin {twinSpun:F1}; the front left's farthest slip sideways {driver.farthestSlip:F4}, the twin {twin.farthestSlip:F4}");
            Assert.Greater(twinWent.magnitude, 10f, "the twin drove off");
            Assert.AreEqual(8f, steered, 1e-3f);
            Assert.IsTrue(turning > 0 && straight > 0, $"the outer wheel came and went: there in {turning} frames, none in {straight}");
            Near(twinWent, went, twinWent.magnitude * 0.03f, "the car went as far as its twin and the same way");
            Assert.AreEqual(0, Mathf.DeltaAngle(twinFaces, faces), 3f, "...and faces as it does");
            Assert.AreEqual(twinFastest, fastest, twinFastest * 0.03f, "...and was as fast");
            Assert.AreEqual(twinSpun, spun, twinSpun * 0.03f, "...its wheels turning as fast");
            Assert.Less(body.linearVelocity.magnitude, 0.01f, "the brakes hold it");
            // A class on a wheel's own object is handed that wheel, in simulated code and in a [View]
            var skid = Wheel<PurrWheelCollider>("Car", "RearLeft").GetComponent<Skid>();
            Assert.IsTrue(skid.onGround);
            Assert.Greater(skid.slip, 0f, "the wheel that pulls slips along the ground");
            Assert.AreEqual(driver.rearLeft.rpm, skid.shownRpm, 0.5f, "the [View] read the wheel's rpm");
        }

        // A struct of the game's names other objects: plain C# that hears it in an event is handed the objects showing them
        [UnityTest]
        public IEnumerator AStructInAnEventNamesTheObjectsShowingWhatItRefersTo()
        {
            yield return Until(() => driver.heardAt > 0, 30, "the car's [On, Local] to hear its event");
            var heard = driver.heard;
            Assert.AreEqual(Course.Rests, driver.heardAt);
            Assert.AreSame(driver, heard.driver, "a simulated class");
            Assert.AreSame(driver, heard.through, "...through an interface");
            Assert.AreSame(driver.GetComponent<PurrRigidbody>(), heard.body, "a body");
            Assert.AreSame(Wheel<PurrWheelCollider>("Car", "FrontLeft"), heard.wheel, "a wheel");
            Assert.IsTrue(heard.none is null, "a reference to nothing is null");
            Assert.AreSame(driver.transform, heard.place, "a Transform");
            Assert.AreSame(driver.gameObject, heard.shown, "a GameObject");
            Assert.AreSame(GameObject.Find("Floor").GetComponent<Collider>(), heard.floor, "a collider");
        }

        // Another Wheel Mesh as the game runs: the new one is moved with the turn it had, the old one left; one that would
        // carry the wheel with it, or one that is a file, is refused. And what plain C# writes of the match's wheel is
        // left undone, said once a member
        [UnityTest]
        public IEnumerator AWheelMeshIsChangedAsTheGameRuns()
        {
            var wheel = Wheel<PurrWheelCollider>("Car", "FrontLeft");
            var old = Mesh("Car", "FrontLeft");
            var other = new GameObject("Other").transform;
            other.SetPositionAndRotation(new Vector3(50, 50, 50), driver.transform.rotation * Quaternion.Euler(0, 90, 0));
            wheel.wheelMesh = other;
            yield return null;
            yield return null;
            var left = old.localPosition;
            wheel.GetWorldPose(out var at, out var turned);
            Near(at, other.position, 1e-3f, "the new mesh is on the wheel, under no car");
            Assert.Less(Quaternion.Angle(turned * Quaternion.Euler(0, 90, 0), other.rotation), 1f, "...with its own turn");
            yield return Until(() => driver.steps > Course.Rests + 20, 30, "the car to drive off");
            Near(left, old.localPosition, 1e-6f, "the old one is left");
            wheel.GetWorldPose(out at, out _);
            Near(at, other.position, 1e-3f, "the new one goes with the wheel");

            LogAssert.Expect(LogType.Error, new Regex(@"^Purr: FrontLeft's wheelMesh wasn't changed: Car is the wheel's own object or one above it, so moving it would move the wheel\. Use an object of its own"));
            wheel.wheelMesh = driver.transform;
            Assert.AreSame(other, wheel.wheelMesh);
            Object.Destroy(other.gameObject);
            yield return null;
            yield return null; // (a mesh that is gone is passed over)

            var torque = wheel.motorTorque;
            LogAssert.Expect(LogType.Error, new Regex("^Plain C# can't set motorTorque on FrontLeft's PurrWheelCollider"));
            wheel.motorTorque = torque + 100;
            Assert.AreEqual(torque, wheel.motorTorque, "the match drives its wheels");
        }

        // A mesh taken from its wheel as the car drives and given back is turned on the wheel as it was, however far the
        // wheel had turned and steered as it was taken; one that a script turned meanwhile keeps that turn. And what plain
        // C# reads is each frame's own
        [UnityTest]
        public IEnumerator AWheelMeshGivenBackIsTurnedAsItWas()
        {
            var wheel = Wheel<PurrWheelCollider>("Car", "FrontLeft");
            var mesh = Mesh("Car", "FrontLeft");
            yield return Until(() => driver.steps > Course.Rests + 40, 30, "the car to drive off");
            MeshIsOnTheWheel("Car", "FrontLeft", "driven");
            var rpm = wheel.rpm;
            wheel.wheelMesh = null;
            var steps = driver.steps;
            yield return Until(() => driver.steps > steps + 5, 30, "the car to drive on");
            Assert.AreNotEqual(rpm, wheel.rpm, "a read is of the frame it's made in");
            wheel.wheelMesh = mesh;
            yield return null;
            MeshIsOnTheWheel("Car", "FrontLeft", "given back");

            wheel.wheelMesh = null;
            mesh.localRotation = Quaternion.Euler(0, 90, 0);
            wheel.wheelMesh = mesh;
            yield return null;
            wheel.GetWorldPose(out _, out var turned);
            // (its turn was on the car, and the car has gone a frame's way since)
            Assert.Less(Quaternion.Angle(turned * Quaternion.Euler(0, 90, 0), mesh.rotation), 2f, "a mesh turned meanwhile keeps its new turn");
        }

        // A wheel is of the body it's under, one put under another while it was off too, which Unity tells nothing of
        [UnityTest]
        public IEnumerator AWheelIsOfTheBodyItIsUnder()
        {
            yield return null;
            PurrRigidbody one = new GameObject("One").AddComponent<PurrRigidbody>(), other = new GameObject("Other").AddComponent<PurrRigidbody>();
            var wheel = new GameObject("Loose").AddComponent<PurrWheelCollider>();
            Assert.IsNull(wheel.attachedRigidbody);
            wheel.transform.SetParent(one.transform);
            Assert.AreSame(one, wheel.attachedRigidbody);
            wheel.gameObject.SetActive(false);
            wheel.transform.SetParent(other.transform);
            Assert.AreSame(other, wheel.attachedRigidbody, "put under another while off");
            wheel.gameObject.SetActive(true);
            Assert.AreSame(other, wheel.attachedRigidbody, "...and on again");
            wheel.transform.SetParent(one.transform);
            Assert.AreSame(one, wheel.attachedRigidbody, "put under another while on");
            Object.Destroy(one.gameObject);
            Object.Destroy(other.gameObject);
        }

        // What a read costs plain C#, in Play Mode: 10,000 of each, the least of five rounds, logged beside Unity's
        [UnityTest]
        public IEnumerator AReadOfAPurrWheelColliderCostsLittle()
        {
            yield return null;
            var wheel = Wheel<PurrWheelCollider>("Car", "FrontLeft");
            var its = Wheel<WheelCollider>("UnityCar", "FrontLeft");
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
            float Posed()
            {
                wheel.GetWorldPose(out var at, out _);
                return at.y;
            }
            float ItsPosed()
            {
                its.GetWorldPose(out var at, out _);
                return at.y;
            }
            float Hit() => wheel.GetGroundHit(out var hit) ? hit.force : 0;
            float ItsHit() => its.GetGroundHit(out var hit) ? hit.force : 0;
            double rpm = Least(() => wheel.rpm), pose = Least(Posed), ground = Least(Hit);
            // ...and what a frame costs for each Wheel Mesh, with nothing moved since the last
            var meshes = Object.FindObjectsByType<PurrWheelCollider>(FindObjectsSortMode.None).Count(w => w.wheelMesh != null);
            Assert.Greater(meshes, 0, "the scene's cars have Wheel Meshes");
            var shown = Least(() =>
            {
                PurrRunner.WheelsPlaced(runner);
                return 0;
            }) / meshes;
            Debug.Log($"[measured] Wheels shown: {shown:F3} microseconds a Wheel Mesh a frame, of {meshes}");
            Debug.Log($"[measured] Wheels a read in microseconds: rpm {rpm:F3}, Unity's {Least(() => its.rpm):F3}; GetWorldPose {pose:F3}, Unity's {Least(ItsPosed):F3}; GetGroundHit {ground:F3}, Unity's {Least(ItsHit):F3}");
            Assert.Less(rpm, 5, "a read of rpm");
            Assert.Less(pose, 10, "a read of GetWorldPose");
        }
    }
}
#endif
