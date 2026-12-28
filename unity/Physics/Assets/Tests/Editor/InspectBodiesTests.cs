// A PurrRigidbody and a PurrWheelCollider in an Inspector in Play (PurrInspectedBodies): their
// saved fields hold the match's body and wheel, and one changed there is the match's; what the match made something else of (a collider, a joint) is
// greyed. Its members, which plain C# reads the match's body by, say what the match has.

using System;
using System.Collections;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard.EditorTests
{
    public class InspectBodiesTests
    {
        static IEnumerator Frames(int count)
        {
            for (var i = 0; i < count; i++) yield return null;
        }

        static void Change(Object of, Action<SerializedObject> change)
        {
            var serialized = new SerializedObject(of);
            change(serialized);
            serialized.ApplyModifiedProperties();
            Undo.FlushUndoRecordObjects();
        }

        [UnityTest]
        public IEnumerator ABodyInTheInspectorIsTheMatchs()
        {
            Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            EditorSceneManager.OpenScene("Assets/Scenes/Bodies.unity", OpenSceneMode.Single);
            yield return new EnterPlayMode();
            Session.Start(); // The scene has no runner of its own, and the one made for it starts no match by itself
            {
                // Its own scope: what a lambda holds of one open before Play goes as the scripts load again
                PurrRigidbody towed = null;
                var started = EditorApplication.timeSinceStartup;
                while (true)
                {
                    var shown = GameObject.Find("Towed");
                    towed = shown != null ? shown.GetComponent<PurrRigidbody>() : null;
                    var r = PurrRunner.current;
                    if (r != null && r.running && towed != null && !r.EntityOf(shown).IsNull) break;
                    Assert.Less(EditorApplication.timeSinceStartup - started, 60, "the match shows the Towed ball");
                    yield return null;
                }
                var runner = PurrRunner.current;
                Assert.IsTrue(runner.Pause(), $"the match pauses: {runner.travel.why}");
                yield return Frames(2);
                PurrInspected.Fill(towed.gameObject);
                PurrInspected.Greyed();
                Assert.AreEqual(HideFlags.None, towed.hideFlags, "this machine runs the match");
                Assert.AreEqual(HideFlags.NotEditable, towed.GetComponent<SphereCollider>().hideFlags, "the match's shape was made from the collider");
                Assert.AreEqual(HideFlags.None, towed.transform.hideFlags);

                Change(towed, s =>
                {
                    s.FindProperty("m_Mass").floatValue = 7;
                    s.FindProperty("m_LinearDamping").floatValue = 0.5f;
                    s.FindProperty("m_UseGravity").boolValue = true;
                    s.FindProperty("m_IsKinematic").boolValue = true;
                    s.FindProperty("m_ImplicitCom").boolValue = false;
                    s.FindProperty("m_CenterOfMass").vector3Value = new Vector3(0.1f, 0.2f, 0.3f);
                    s.FindProperty("m_CollisionDetection").intValue = (int)CollisionDetectionMode.ContinuousDynamic;
                });
                yield return Frames(2);
                Assert.AreEqual(7f, towed.mass, "the match's mass");
                Assert.AreEqual(0.5f, towed.linearDamping);
                Assert.IsTrue(towed.useGravity);
                Assert.IsTrue(towed.isKinematic);
                Assert.IsFalse(towed.automaticCenterOfMass);
                Assert.AreEqual(new Vector3(0.1f, 0.2f, 0.3f), towed.centerOfMass);

                // What the object was left with is the match's again as it's looked at
                var stale = new SerializedObject(towed);
                stale.FindProperty("m_Mass").floatValue = 1;
                stale.FindProperty("m_IsKinematic").boolValue = false;
                stale.FindProperty("m_CollisionDetection").intValue = 0;
                stale.ApplyModifiedPropertiesWithoutUndo();
                PurrInspected.Fill(towed.gameObject);
                stale.Update();
                Assert.AreEqual(7f, stale.FindProperty("m_Mass").floatValue);
                Assert.IsTrue(stale.FindProperty("m_IsKinematic").boolValue);
                Assert.AreEqual((int)CollisionDetectionMode.ContinuousDynamic, stale.FindProperty("m_CollisionDetection").intValue);
                Change(towed, s => s.FindProperty("m_IsKinematic").boolValue = false);

                // The build left this body without the component that locks one: said, and the box is as it was
                LogAssert.Expect(LogType.Warning, new Regex("Constraints of Towed's PurrRigidbody wasn't changed in the match: .*Set it outside Play"));
                Change(towed, s => s.FindProperty("m_Constraints").intValue = (int)RigidbodyConstraints.FreezePositionX);
                Assert.AreEqual(0, new SerializedObject(towed).FindProperty("m_Constraints").intValue);

                // A joint: the match's was worked out from its numbers
                var hinge = GameObject.Find("Wheel");
                PurrInspected.Fill(hinge);
                PurrInspected.Greyed();
                Assert.AreEqual(HideFlags.NotEditable, hinge.GetComponent<PurrHingeJoint>().hideFlags);
                PurrInspected.Fill(hinge);
                PurrInspected.Greyed();
                Assert.AreEqual(HideFlags.None, towed.GetComponent<SphereCollider>().hideFlags, "no Inspector shows the ball now");

                // The match goes on with the body as it was changed: with gravity, the ball falls
                var from = towed.position.y;
                Assert.IsTrue(runner.Resume());
                started = EditorApplication.timeSinceStartup;
                while (towed.position.y > from - 0.5f)
                {
                    Assert.Less(EditorApplication.timeSinceStartup - started, 10, "the ball falls");
                    yield return null;
                }
            }
            yield return new ExitPlayMode();
        }

        // A car's wheel tuned as it stands, in the Inspector: each number by the object's own size, though the match has
        // them by the world's (the Big car is 1.5 times the size of what its wheels' fields say)
        [UnityTest]
        public IEnumerator AWheelInTheInspectorIsTheMatchs()
        {
            Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            EditorSceneManager.OpenScene("Assets/Scenes/Wheels.unity", OpenSceneMode.Single);
            yield return new EnterPlayMode();
            Session.Start();
            {
                PurrWheelCollider wheel = null;
                var started = EditorApplication.timeSinceStartup;
                while (true)
                {
                    var car = GameObject.Find("Big");
                    wheel = car != null ? car.transform.Find("Wheels/FrontLeft").GetComponent<PurrWheelCollider>() : null;
                    var r = PurrRunner.current;
                    if (r != null && r.running && wheel != null && !r.EntityOf(wheel.gameObject).IsNull && wheel.isGrounded) break;
                    Assert.Less(EditorApplication.timeSinceStartup - started, 60, "the match shows the Big car on its wheels");
                    yield return null;
                }
                var runner = PurrRunner.current;
                Assert.IsTrue(runner.Pause(), $"the match pauses: {runner.travel.why}");
                yield return Frames(2);
                PurrInspected.Fill(wheel.gameObject);
                PurrInspected.Greyed();
                Assert.AreEqual(HideFlags.None, wheel.hideFlags, "this machine runs the match");
                var saved = new SerializedObject(wheel);
                Assert.AreEqual(0.4f, saved.FindProperty("m_Radius").floatValue, 1e-5f, "looked at, it has what it was made with");
                Assert.AreEqual(0, saved.FindProperty("m_ExcludeLayers").intValue);
                Assert.Less(saved.FindProperty("m_Center").vector3Value.magnitude, 1e-4f);

                Change(wheel, s =>
                {
                    s.FindProperty("m_Mass").floatValue = 40;
                    s.FindProperty("m_Radius").floatValue = 0.5f;
                    s.FindProperty("m_SuspensionDistance").floatValue = 0.2f;
                    s.FindProperty("m_Center").vector3Value = new Vector3(0.1f, 0.2f, 0.3f);
                    s.FindProperty("m_SuspensionSpring.spring").floatValue = 50000;
                    s.FindProperty("m_SuspensionSpring.targetPosition").floatValue = 0.25f;
                    s.FindProperty("m_ForwardFriction.m_Stiffness").floatValue = 2;
                    s.FindProperty("m_SidewaysFriction.m_AsymptoteSlip").floatValue = 0.6f;
                    s.FindProperty("m_ExcludeLayers").intValue = 1 << 8 | 1 << 31;
                });
                yield return Frames(2);
                Assert.AreEqual(40f, wheel.mass, "the match's mass");
                Assert.AreEqual(0.5f, wheel.radius, 1e-5f);
                Assert.AreEqual(0.2f, wheel.suspensionDistance, 1e-5f);
                Assert.Less((wheel.center - new Vector3(0.1f, 0.2f, 0.3f)).magnitude, 1e-4f, $"its center, on its object: {wheel.center:F4}");
                Assert.AreEqual(50000f, wheel.suspensionSpring.spring);
                Assert.AreEqual(4500f, wheel.suspensionSpring.damper, "what wasn't changed is as it was");
                Assert.AreEqual(0.25f, wheel.suspensionSpring.targetPosition);
                Assert.AreEqual(2f, wheel.forwardFriction.stiffness);
                Assert.AreEqual(0.4f, wheel.forwardFriction.extremumSlip, "...in a curve too");
                Assert.AreEqual(0.6f, wheel.sidewaysFriction.asymptoteSlip);
                Assert.AreEqual(1 << 8 | 1 << 31, wheel.excludeLayers.value);

                // Its checkbox is the match's; its Wheel Mesh is this machine's, and followed from here on
                Change(wheel, s => s.FindProperty("m_Enabled").boolValue = false);
                yield return Frames(2);
                Assert.IsFalse(wheel.enabled, "off in the match");
                Change(wheel, s => s.FindProperty("m_Enabled").boolValue = true);
                yield return Frames(2);
                Assert.IsTrue(wheel.enabled);
                var mesh = new GameObject("Mesh").transform;
                Change(wheel, s => s.FindProperty("m_WheelMesh").objectReferenceValue = mesh);
                yield return Frames(2);
                wheel.GetWorldPose(out var at, out _);
                Assert.Less((at - mesh.position).magnitude, 1e-3f, "the mesh given in the Inspector is on the wheel");

                // What the object was left with is the match's again as it's looked at
                var stale = new SerializedObject(wheel);
                stale.FindProperty("m_Radius").floatValue = 1;
                stale.FindProperty("m_ExcludeLayers").intValue = 0;
                stale.FindProperty("m_ForwardFriction.m_Stiffness").floatValue = 1;
                stale.ApplyModifiedPropertiesWithoutUndo();
                PurrInspected.Fill(wheel.gameObject);
                stale.Update();
                Assert.AreEqual(0.5f, stale.FindProperty("m_Radius").floatValue, 1e-5f);
                Assert.AreEqual(1 << 8 | 1 << 31, stale.FindProperty("m_ExcludeLayers").intValue);
                Assert.AreEqual(2f, stale.FindProperty("m_ForwardFriction.m_Stiffness").floatValue);
                Assert.IsTrue(runner.Resume());
            }
            yield return new ExitPlayMode();
        }

        // A car tuned in the Inspector while it plays
        [UnityTest]
        public IEnumerator ACarInTheInspectorIsTheMatchs()
        {
            Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            EditorSceneManager.OpenScene("Assets/Scenes/Pedals.unity", OpenSceneMode.Single);
            yield return new EnterPlayMode();
            Session.Start();
            {
                PurrCar car = null;
                var started = EditorApplication.timeSinceStartup;
                while (true)
                {
                    var on = GameObject.Find("Racer");
                    car = on != null ? on.GetComponent<PurrCar>() : null;
                    var r = PurrRunner.current;
                    if (r != null && r.running && car != null && !r.EntityOf(on).IsNull && car.speed > 1) break;
                    Assert.Less(EditorApplication.timeSinceStartup - started, 60, "the match drives the Racer");
                    yield return null;
                }
                var runner = PurrRunner.current;
                Assert.IsTrue(runner.Pause(), $"the match pauses: {runner.travel.why}");
                yield return Frames(2);
                PurrInspected.Fill(car.gameObject);
                var saved = new SerializedObject(car);
                Assert.AreEqual(30f, saved.FindProperty("m_TopSpeed").floatValue, "looked at, it has what it was made with");
                Assert.AreEqual((int)CarDrive.All, saved.FindProperty("m_Drive").intValue);
                Change(car, s =>
                {
                    s.FindProperty("m_Drive").intValue = (int)CarDrive.Front;
                    s.FindProperty("m_TopSpeed").floatValue = 12;
                    s.FindProperty("m_BrakeForce").floatValue = 5;
                    s.FindProperty("m_Downforce").floatValue = 1;
                });
                yield return Frames(2);
                Assert.AreEqual(CarDrive.Front, car.drive, "the match's drive");
                Assert.AreEqual(12f, car.topSpeed);
                Assert.AreEqual(5f, car.brakeForce);
                Assert.AreEqual(1f, car.downforce);
                Assert.AreEqual(10f, car.reverseSpeed, "what wasn't changed is as it was");
                Assert.IsTrue(runner.Resume());
            }
            yield return new ExitPlayMode();
        }
    }
}
