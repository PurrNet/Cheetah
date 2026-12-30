// "Make bodies simulated" (PurrBodies.MakeSimulated; a right-click on an object in the Hierarchy, PurrNet Cheetah >
// Make Bodies Simulated, and on a Rigidbody, a WheelCollider or a joint in the Inspector, Make Simulated (PurrRigidbody),
// for its object alone): Unity's own Rigidbody, wheels and joints on an object and under it become the package's of their
// names with their values, a joint's Connected Body the body's replacement, a car whole; what UnityOnlyPhysics keeps stays Unity's, and so does a body
// another component of Unity's requires, which is said. This project's scenes are made
// through it (Assets/Editor/Setup.cs, Simulated), and the 2D project's the same.

using System.Collections.Generic;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using PurrFixedJoint = PurrNet.Cheetah.PurrFixedJoint;
using PurrHingeJoint = PurrNet.Cheetah.PurrHingeJoint;
using PurrRigidbody = PurrNet.Cheetah.PurrRigidbody;
using PurrWheelCollider = PurrNet.Cheetah.PurrWheelCollider;

namespace Yard.EditorTests
{
    public class MakeSimulatedTests
    {
        readonly List<GameObject> made = new List<GameObject>();

        [TearDown]
        public void Gone()
        {
            foreach (var o in made)
                if (o != null) Object.DestroyImmediate(o);
            made.Clear();
        }

        GameObject Make(string name, GameObject parent = null)
        {
            var o = new GameObject(name);
            made.Add(o);
            if (parent != null) o.transform.SetParent(parent.transform, false);
            return o;
        }

        [Test]
        public void ABodyAndTheJointOnItBecomeThePackagesWithTheirValues()
        {
            var rig = Make("Rig");
            var cart = Make("Cart", rig);
            var body = cart.AddComponent<Rigidbody>();
            body.mass = 3;
            body.linearDamping = 0.5f;
            body.angularDamping = 0.25f;
            body.useGravity = false;
            body.constraints = RigidbodyConstraints.FreezeRotationZ | RigidbodyConstraints.FreezePositionY;
            var hook = Make("Hook", rig);
            hook.AddComponent<Rigidbody>().isKinematic = true;
            var hinge = hook.AddComponent<HingeJoint>();
            hinge.connectedBody = body;
            hinge.anchor = new Vector3(1, 2, 3);
            hinge.axis = new Vector3(0, 0, 1);
            hinge.useLimits = true;
            hinge.limits = new JointLimits { min = -30, max = 45 };
            hinge.useMotor = true;
            hinge.motor = new JointMotor { targetVelocity = 90, force = 10 };

            Assert.AreEqual(3, PurrBodies.MakeSimulated(rig), "two bodies and a joint were made the package's");

            Assert.IsNull(cart.GetComponent<Rigidbody>(), "Cart has no Rigidbody of Unity's");
            Assert.IsNull(hook.GetComponent<Rigidbody>(), "Hook has no Rigidbody of Unity's");
            Assert.IsNull(hook.GetComponent<HingeJoint>(), "Hook has no HingeJoint of Unity's");
            var purr = cart.GetComponent<PurrRigidbody>();
            Assert.IsNotNull(purr, "Cart has a PurrRigidbody");
            Assert.AreEqual(3f, purr.mass);
            Assert.AreEqual(0.5f, purr.linearDamping);
            Assert.AreEqual(0.25f, purr.angularDamping);
            Assert.IsFalse(purr.useGravity, "Use Gravity came off with it");
            Assert.IsFalse(purr.isKinematic);
            Assert.AreEqual(RigidbodyConstraints.FreezeRotationZ | RigidbodyConstraints.FreezePositionY, purr.constraints);
            Assert.IsTrue(hook.GetComponent<PurrRigidbody>().isKinematic, "Hook's body is kinematic as it was");
            var joint = hook.GetComponent<PurrHingeJoint>();
            Assert.IsNotNull(joint, "Hook has a PurrHingeJoint");
            Assert.AreSame(purr, joint.connectedBody, "its Connected Body is Cart's PurrRigidbody");
            Assert.AreEqual(new Vector3(1, 2, 3), joint.anchor);
            Assert.AreEqual(new Vector3(0, 0, 1), joint.axis);
            Assert.IsTrue(joint.useLimits && joint.useMotor);
            Assert.AreEqual(-30f, joint.limits.min);
            Assert.AreEqual(45f, joint.limits.max);
            Assert.AreEqual(90f, joint.motor.targetVelocity);
            Assert.AreEqual(10f, joint.motor.force);

            Assert.AreEqual(0, PurrBodies.MakeSimulated(rig), "again, there is nothing of Unity's left to make");
        }

        // Two objects with no object above both, the second welded to the first. Either made alone brings the other: the
        // body a joint holds to, and the joint that holds to a body, so the weld's Connected Body is never lost
        [Test]
        public void AJointToAnotherObjectsBodyBringsItAlong()
        {
            foreach (var given in new[] { "Second", "First", "both" })
            {
                var first = Make("First");
                var body = first.AddComponent<Rigidbody>();
                var second = Make("Second");
                second.AddComponent<Rigidbody>();
                second.AddComponent<FixedJoint>().connectedBody = body;
                var apart = Make("Apart");
                apart.AddComponent<Rigidbody>();

                var made = given == "both" ? PurrBodies.MakeSimulated(new[] { second, first }) : PurrBodies.MakeSimulated(given == "First" ? first : second);

                Assert.AreEqual(3, made, $"given {given}: two bodies and the weld");
                Assert.IsNull(first.GetComponent<Rigidbody>(), $"given {given}: First has no Rigidbody of Unity's");
                Assert.IsNull(second.GetComponent<Rigidbody>(), $"given {given}: Second has none");
                Assert.IsNull(second.GetComponent<FixedJoint>(), $"given {given}: nor a FixedJoint of Unity's");
                Assert.IsNotNull(first.GetComponent<PurrRigidbody>(), $"given {given}: First has a PurrRigidbody");
                Assert.AreSame(first.GetComponent<PurrRigidbody>(), second.GetComponent<PurrFixedJoint>().connectedBody, $"given {given}: the weld holds to it");
                Assert.IsNotNull(apart.GetComponent<Rigidbody>(), $"given {given}: an object no joint ties to them is as it was");
                Gone();
            }
        }

        // A joint to a body UnityOnlyPhysics keeps: the body stays Unity's, the joint is the package's, which names no
        // body of Unity's, and the line says so
        [Test]
        public void AJointToABodyKeptUnitysIsSaid()
        {
            var first = Make("First");
            first.AddComponent<UnityOnlyPhysics>();
            var body = first.AddComponent<Rigidbody>();
            var second = Make("Second");
            second.AddComponent<Rigidbody>();
            second.AddComponent<FixedJoint>().connectedBody = body;
            LogAssert.Expect(LogType.Warning, new Regex(@"^Purr: Second's PurrFixedJoint is disconnected: its Connected Body, First's Rigidbody, stays Unity's \(UnityOnlyPhysics\)\. Remove the UnityOnlyPhysics above First, or add one to Second\.$"));

            Assert.AreEqual(2, PurrBodies.MakeSimulated(second));
            Assert.IsNull(second.GetComponent<PurrFixedJoint>().connectedBody);
            Assert.IsNotNull(first.GetComponent<Rigidbody>(), "First is as it was");
            Assert.IsNull(first.GetComponent<PurrRigidbody>());
        }

        // ...and the other way: a joint UnityOnlyPhysics keeps, whose Connected Body is made the package's
        [Test]
        public void AJointKeptUnitysToABodyMadeIsSaid()
        {
            var first = Make("First");
            var body = first.AddComponent<Rigidbody>();
            var second = Make("Second");
            second.AddComponent<UnityOnlyPhysics>();
            second.AddComponent<Rigidbody>();
            second.AddComponent<FixedJoint>().connectedBody = body;
            LogAssert.Expect(LogType.Warning, new Regex(@"^Purr: Second's FixedJoint is disconnected: it stays Unity's \(UnityOnlyPhysics\), but First's Rigidbody is now simulated\. Add UnityOnlyPhysics to First too, or remove it above Second\.$"));

            Assert.AreEqual(1, PurrBodies.MakeSimulated(first));
            Assert.IsNotNull(second.GetComponent<FixedJoint>(), "Second's joint stays Unity's");
            Assert.IsNotNull(second.GetComponent<Rigidbody>(), "...with its Rigidbody");
        }

        [Test]
        public void WhatUnityOnlyPhysicsKeepsStaysUnitys()
        {
            var kept = Make("Kept");
            kept.AddComponent<UnityOnlyPhysics>();
            kept.AddComponent<Rigidbody>();
            var under = Make("Under", kept);
            under.AddComponent<Rigidbody>();
            under.AddComponent<FixedJoint>();

            Assert.AreEqual(0, PurrBodies.MakeSimulated(kept));
            Assert.IsNotNull(kept.GetComponent<Rigidbody>(), "the object's own Rigidbody stays");
            Assert.IsNotNull(under.GetComponent<Rigidbody>(), "one under it stays");
            Assert.IsNotNull(under.GetComponent<FixedJoint>(), "...and its joint");
            Assert.IsNull(kept.GetComponent<PurrRigidbody>());
            Assert.IsNull(under.GetComponent<PurrRigidbody>());
        }

        // Unity won't remove a Rigidbody a component beside it requires (ConstantForce, here): the package's is added
        // with its values, Unity's stays, and the line says which component holds it
        [Test]
        public void ABodyAnotherComponentRequiresStaysAndIsSaid()
        {
            var pushed = Make("Pushed");
            pushed.AddComponent<Rigidbody>().mass = 4;
            pushed.AddComponent<ConstantForce>();
            LogAssert.Expect(LogType.Warning, new Regex(@"^Purr: Pushed's Rigidbody wasn't removed, because ConstantForce requires it\. .*remove the Rigidbody\.$"));

            Assert.AreEqual(0, PurrBodies.MakeSimulated(pushed));
            Assert.IsNotNull(pushed.GetComponent<Rigidbody>(), "Unity's Rigidbody stays, which ConstantForce requires");
            Assert.AreEqual(4f, pushed.GetComponent<PurrRigidbody>().mass, "the package's has its Mass");
        }

        // The Hierarchy's entry (Unity lists what is under GameObject in an object's right-click menu): what is selected,
        // and all under it
        [Test]
        public void TheObjectsMenuMakesWhatIsSelectedAndAllUnderIt()
        {
            var rig = Make("Rig");
            var under = Make("Under", rig);
            under.AddComponent<Rigidbody>().mass = 2;
            var apart = Make("Apart");
            apart.AddComponent<Rigidbody>();
            var before = Selection.objects;
            try
            {
                Selection.objects = new Object[] { rig };
                LogAssert.Expect(LogType.Log, new Regex(@"^Purr: converted 1 bodies, wheels and joints on the selected and connected objects"));
                Assert.IsTrue(EditorApplication.ExecuteMenuItem("GameObject/PurrNet Cheetah/Make Bodies Simulated"), "the entry is there, and enabled with an object selected");
            }
            finally { Selection.objects = before; }

            Assert.IsNull(under.GetComponent<Rigidbody>(), "Under has no Rigidbody of Unity's");
            Assert.AreEqual(2f, under.GetComponent<PurrRigidbody>().mass, "...and a PurrRigidbody with its Mass");
            Assert.IsNotNull(apart.GetComponent<Rigidbody>(), "an object that wasn't selected is as it was");
        }

        // A component's own menu in the Inspector: its object's body and joints and what those hold it to, nothing under it
        [Test]
        public void AComponentsMenuMakesItsObjectAndWhatItsJointsHoldItTo()
        {
            var door = Make("Door");
            door.AddComponent<Rigidbody>();
            var frame = Make("Frame");
            var held = frame.AddComponent<Rigidbody>();
            door.AddComponent<HingeJoint>().connectedBody = held;
            var knob = Make("Knob", door);
            knob.AddComponent<Rigidbody>();

            Assert.AreEqual(3, PurrBodies.MakeSimulatedOn(door), "Door's body and hinge, and the body the hinge holds it to");

            Assert.IsNotNull(door.GetComponent<PurrRigidbody>(), "Door has a PurrRigidbody");
            Assert.AreSame(frame.GetComponent<PurrRigidbody>(), door.GetComponent<PurrHingeJoint>().connectedBody, "its hinge holds to Frame's");
            Assert.IsNull(door.GetComponent<Rigidbody>());
            Assert.IsNotNull(knob.GetComponent<Rigidbody>(), "a body under it, which no joint ties to it, is as it was");
            Assert.IsNull(knob.GetComponent<PurrRigidbody>());
        }

        // A car of Unity's: a Rigidbody, and two wheels on objects under it
        GameObject Car(out WheelCollider front, out WheelCollider rear)
        {
            var car = Make("Car");
            car.AddComponent<Rigidbody>().mass = 1200;
            front = Make("Front", car).AddComponent<WheelCollider>();
            rear = Make("Rear", car).AddComponent<WheelCollider>();
            return car;
        }

        [Test]
        public void ACarsWheelsBecomeThePackagesWithTheirValues()
        {
            var car = Car(out var front, out var rear);
            front.mass = 30;
            front.radius = 0.35f;
            front.wheelDampingRate = 0.5f;
            front.suspensionDistance = 0.2f;
            front.forceAppPointDistance = 0.1f;
            front.center = new Vector3(0.1f, 0.2f, 0.3f);
            front.suspensionSpring = new JointSpring { spring = 20000, damper = 3000, targetPosition = 0.25f };
            front.forwardFriction = new WheelFrictionCurve { extremumSlip = 0.3f, extremumValue = 1.1f, asymptoteSlip = 0.7f, asymptoteValue = 0.6f, stiffness = 2 };
            front.sidewaysFriction = new WheelFrictionCurve { extremumSlip = 0.15f, extremumValue = 0.9f, asymptoteSlip = 0.45f, asymptoteValue = 0.7f, stiffness = 1.5f };
            front.excludeLayers = 1 << 8 | 1 << 31;
            rear.enabled = false;

            Assert.AreEqual(3, PurrBodies.MakeSimulated(car), "a body and two wheels");

            Assert.IsEmpty(car.GetComponentsInChildren<WheelCollider>(true), "no wheel of Unity's is left");
            Assert.AreEqual(1200f, car.GetComponent<PurrRigidbody>().mass);
            var wheel = car.transform.Find("Front").GetComponent<PurrWheelCollider>();
            Assert.IsNotNull(wheel, "Front has a PurrWheelCollider");
            Assert.AreEqual(30f, wheel.mass);
            Assert.AreEqual(0.35f, wheel.radius);
            Assert.AreEqual(0.5f, wheel.wheelDampingRate);
            Assert.AreEqual(0.2f, wheel.suspensionDistance);
            Assert.AreEqual(0.1f, wheel.forceAppPointDistance);
            Assert.AreEqual(new Vector3(0.1f, 0.2f, 0.3f), wheel.center);
            Assert.AreEqual(20000f, wheel.suspensionSpring.spring);
            Assert.AreEqual(3000f, wheel.suspensionSpring.damper);
            Assert.AreEqual(0.25f, wheel.suspensionSpring.targetPosition);
            Assert.AreEqual(0.3f, wheel.forwardFriction.extremumSlip);
            Assert.AreEqual(1.1f, wheel.forwardFriction.extremumValue);
            Assert.AreEqual(0.7f, wheel.forwardFriction.asymptoteSlip);
            Assert.AreEqual(0.6f, wheel.forwardFriction.asymptoteValue);
            Assert.AreEqual(2f, wheel.forwardFriction.stiffness);
            Assert.AreEqual(0.15f, wheel.sidewaysFriction.extremumSlip);
            Assert.AreEqual(1.5f, wheel.sidewaysFriction.stiffness);
            Assert.AreEqual(1 << 8 | 1 << 31, wheel.excludeLayers.value);
            Assert.IsNull(wheel.wheelMesh, "its Wheel Mesh is the package's own, and none is guessed");
            Assert.IsTrue(wheel.enabled);
            Assert.IsFalse(car.transform.Find("Rear").GetComponent<PurrWheelCollider>().enabled, "Rear is off as it was");
            Assert.AreSame(car.GetComponent<PurrRigidbody>(), wheel.attachedRigidbody);
        }

        // A wheel or a body made alone brings the rest of its car: half a car's wheels would hold up nothing. A body of
        // its own on the way up has the wheels under it
        [Test]
        public void AWheelOrABodyAloneBringsTheWholeCar()
        {
            foreach (var given in new[] { "Car", "Front" })
            {
                var car = Car(out _, out _);
                var trailer = Make("Trailer", car);
                trailer.AddComponent<Rigidbody>();
                Make("TrailerWheel", trailer).AddComponent<WheelCollider>();

                Assert.AreEqual(3, PurrBodies.MakeSimulatedOn(given == "Car" ? car : car.transform.Find("Front").gameObject), $"given {given}: the body and its two wheels");

                Assert.IsNull(car.GetComponent<Rigidbody>(), $"given {given}");
                Assert.IsNotNull(car.transform.Find("Rear").GetComponent<PurrWheelCollider>(), $"given {given}: the other wheel came along");
                Assert.IsNotNull(trailer.GetComponent<Rigidbody>(), $"given {given}: a body of its own under it is as it was");
                Assert.IsNotNull(trailer.GetComponentInChildren<WheelCollider>(), $"given {given}: ...and its wheel");
                Gone();
            }
        }

        [Test]
        public void AWheelKeptUnitysOnACarMadeIsSaid()
        {
            var car = Car(out var front, out _);
            front.gameObject.AddComponent<UnityOnlyPhysics>();
            LogAssert.Expect(LogType.Warning, new Regex(@"^Purr: Front's WheelCollider holds nothing up now: it stays Unity's \(UnityOnlyPhysics\), but Car's Rigidbody is simulated\. Add UnityOnlyPhysics to Car too, or remove it above Front\.$"));

            Assert.AreEqual(2, PurrBodies.MakeSimulated(car));
            Assert.IsNotNull(car.GetComponentInChildren<WheelCollider>(), "Front's stays");
        }

        // A placed prefab's own Rigidbody says which of the prefab's it is. The package's is none of them, and one that said
        // it was is dropped by Unity, on a Redo and as the scene is opened again
        [Test]
        public void APlacedPrefabKeepsItsJointWhenItsSceneIsOpenedAgain()
        {
            const string prefab = "Assets/MadeTruck.prefab", level = "Assets/MadeLevel.unity";
            try
            {
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene);
                var truck = new GameObject("Truck");
                truck.AddComponent<Rigidbody>().mass = 5;
                var door = new GameObject("Door");
                door.transform.SetParent(truck.transform, false);
                door.AddComponent<HingeJoint>().connectedBody = truck.GetComponent<Rigidbody>();
                var asset = PrefabUtility.SaveAsPrefabAsset(truck, prefab);
                Object.DestroyImmediate(truck);
                var placed = (GameObject)PrefabUtility.InstantiatePrefab(asset);

                Assert.AreEqual(3, PurrBodies.MakeSimulated(placed, true), "two bodies and a joint were made the package's");
                LogAssert.NoUnexpectedReceived(); // Nothing is kept Unity's here, so nothing is disconnected
                Undo.PerformUndo();
                Undo.PerformRedo();
                Assert.IsNotNull(placed.GetComponentInChildren<PurrHingeJoint>(), "made again after an Undo, the door has its hinge");

                Assert.IsTrue(EditorSceneManager.SaveScene(SceneManager.GetActiveScene(), level));
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene);
                var opened = EditorSceneManager.OpenScene(level).GetRootGameObjects()[0];
                var body = opened.GetComponent<PurrRigidbody>();
                Assert.IsNotNull(body, "opened again, Truck has its PurrRigidbody");
                Assert.AreEqual(5f, body.mass);
                var joint = opened.GetComponentInChildren<PurrHingeJoint>();
                Assert.IsNotNull(joint, "...and Door its PurrHingeJoint");
                Assert.AreSame(body, joint.connectedBody, "...which holds it to Truck");
                Assert.IsNull(opened.GetComponentInChildren<Rigidbody>(), "no Rigidbody of Unity's came back");
            }
            finally
            {
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene);
                AssetDatabase.DeleteAsset(level);
                AssetDatabase.DeleteAsset(prefab);
            }
        }

        // The one value of a Rigidbody the package's has no field for: said as the body is made
        [Test]
        public void ARigidbodysOwnInertiaTensorIsSaid()
        {
            var spun = Make("Spun");
            spun.AddComponent<Rigidbody>().inertiaTensor = new Vector3(1, 2, 3);
            LogAssert.Expect(LogType.Warning, new Regex(@"^Purr: Spun's Rigidbody had a custom Inertia Tensor, which isn't supported\. Its PurrRigidbody computes it from its colliders\. Change the colliders to adjust it\.$"));

            Assert.AreEqual(1, PurrBodies.MakeSimulated(spun));
            Assert.IsNotNull(spun.GetComponent<PurrRigidbody>());
        }
    }
}
