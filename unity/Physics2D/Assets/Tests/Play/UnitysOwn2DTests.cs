// Unity's own 2D physics, measured where the package's answer was never seen against it: what Unity sends as a
// touching pair is ignored, what an endless cast's fraction is and whether it meets
// what is past 10,000 meters, and which way a slider's Angle and a wheel's
// suspension Angle point on an object turned as the scene starts. No match runs: the test's
// own objects, 20,000 meters from the scene's, stepped by the test (SimulationMode2D.Script, Physics2D.Simulate).

using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using UnityEngine;
using UnityEngine.TestTools;

namespace Yard2D.Tests
{
    public class UnitysOwn2DTests
    {
        const float Far = 20000;

        public class Heard : MonoBehaviour
        {
            public int enters, stays, exits;
            void OnCollisionEnter2D(Collision2D other) => enters++;
            void OnCollisionStay2D(Collision2D other) => stays++;
            void OnCollisionExit2D(Collision2D other) => exits++;
        }

        readonly List<GameObject> made = new List<GameObject>();
        SimulationMode2D modeBefore;

        [SetUp]
        public void StepByHand()
        {
            modeBefore = Physics2D.simulationMode;
            Physics2D.simulationMode = SimulationMode2D.Script;
        }

        [TearDown]
        public void Gone()
        {
            foreach (var o in made)
                if (o != null) Object.DestroyImmediate(o);
            made.Clear();
            Physics2D.simulationMode = modeBefore;
        }

        GameObject Make(string name, Vector2 at, float turned = 0)
        {
            var o = new GameObject(name);
            o.transform.SetPositionAndRotation(at, Quaternion.Euler(0, 0, turned));
            made.Add(o);
            return o;
        }

        // A step of Unity's, sent its messages, and a frame
        static IEnumerator Step(int steps)
        {
            for (var i = 0; i < steps; i++)
            {
                Physics2D.Simulate(Time.fixedDeltaTime);
                yield return null;
            }
        }

        [UnityTest]
        public IEnumerator WhatUnitySendsAsATouchingPairIsIgnored()
        {
            var floor = Make("Floor", new Vector2(Far, 0)).AddComponent<BoxCollider2D>();
            floor.size = new Vector2(10, 1);
            var crate = Make("Crate", new Vector2(Far, 1));
            crate.AddComponent<Rigidbody2D>();
            var box = crate.AddComponent<BoxCollider2D>();
            var heard = crate.AddComponent<Heard>();
            yield return Step(40);
            Assert.AreEqual(1, heard.enters, "the crate landed on the floor");
            Assert.IsTrue(box.IsTouching(floor), "...and rests on it");
            var stays = heard.stays;

            Physics2D.IgnoreCollision(box, floor, true);
            var exits = new List<int>();
            for (var i = 0; i < 10; i++)
            {
                yield return Step(1);
                exits.Add(heard.exits);
            }
            Debug.Log($"[measured] a touching pair ignored, Unity {Application.unityVersion}: OnCollisionExit2D after each of ten steps {string.Join(", ", exits)}; " +
                      $"OnCollisionStay2D {heard.stays - stays} more times; the crate at {crate.transform.position.y - 0.5f:F4} over the floor's top");
            Assert.Less(crate.transform.position.y, 0.9f, "the crate falls through the floor it ignores");
            Assert.AreEqual(1, exits[0], "Unity sends OnCollisionExit2D in the first step after the ignore");
            Assert.AreEqual(1, exits[9], "...once");
            Assert.AreEqual(stays, heard.stays, "...and no OnCollisionStay2D after it");
        }

        [UnityTest]
        public IEnumerator AnEndlessCastsFractionAndWhatIsPast10000Meters()
        {
            Make("Near", new Vector2(Far + 5, 1000)).AddComponent<BoxCollider2D>();
            Make("Beyond", new Vector2(Far + 15000, 2000)).AddComponent<BoxCollider2D>();
            yield return Step(1);

            var near = Physics2D.Raycast(new Vector2(Far, 1000), Vector2.right);
            var asked = Physics2D.Raycast(new Vector2(Far, 1000), Vector2.right, 10);
            var circle = Physics2D.CircleCast(new Vector2(Far, 1000), 0.25f, Vector2.right);
            var beyond = Physics2D.Raycast(new Vector2(Far, 2000), Vector2.right);
            var beyondCircle = Physics2D.CircleCast(new Vector2(Far, 2000), 0.25f, Vector2.right);
            Debug.Log($"[measured] endless casts, Unity {Application.unityVersion}: a ray to a box 4.5 away hits at {near.distance:F4} with fraction {near.fraction:F6}; " +
                      $"asked to 10, fraction {asked.fraction:F6}; a circle's, {circle.distance:F4} with {circle.fraction:F6}; " +
                      $"a box 14,999.5 away is {(beyond.collider != null ? $"hit at {beyond.distance:F2} with fraction {beyond.fraction:F6}" : "not hit")} by a ray " +
                      $"and {(beyondCircle.collider != null ? $"hit at {beyondCircle.distance:F2} with fraction {beyondCircle.fraction:F6}" : "not hit")} by a circle");
            Assert.IsNotNull(near.collider, "the near box is hit");
            Assert.AreEqual(4.5f, near.distance, 1e-3f);
            Assert.AreEqual(0.45f, asked.fraction, 1e-4f, "a cast given a distance gives the fraction of it");
            Assert.AreEqual(near.distance, near.fraction, 1e-4f, "...and an endless one the distance itself");
            Assert.IsNotNull(beyond.collider, "an endless ray meets what is past 10,000 meters");
        }

        // Which way a slider's Angle and a wheel's suspension Angle point on a body turned as the scene starts. A box
        // held by a slider to the world at Angle 0: unturned, its line is the world's x, and it doesn't fall; turned
        // 90, it falls where the Angle is the body's (its line then the world's y) and doesn't where it's the world's.
        // A wheel held by a static chassis at suspension Angle 90: under an unturned chassis it sags on its spring;
        // under one turned 90 it sags where the Angle is the world's and doesn't where it's the chassis' (its line
        // then the world's x). The unturned two say the rig holds as it should.
        [UnityTest]
        public IEnumerator ATurnedSlidersAndWheelsAngle()
        {
            SliderJoint2D Slider(string name, float y, float turned)
            {
                var o = Make(name, new Vector2(Far, y), turned);
                o.AddComponent<BoxCollider2D>();
                o.AddComponent<Rigidbody2D>();
                var slider = o.AddComponent<SliderJoint2D>();
                slider.autoConfigureConnectedAnchor = true; // Off by default for a SliderJoint2D: its line would pass the world's origin
                slider.autoConfigureAngle = false;
                slider.angle = 0;
                slider.useLimits = false;
                return slider;
            }
            GameObject Wheel(string name, float y, float turned)
            {
                var chassis = Make(name + "Chassis", new Vector2(Far + 10, y), turned);
                chassis.AddComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Static;
                var wheel = Make(name, new Vector2(Far + 10, y));
                wheel.AddComponent<CircleCollider2D>().radius = 0.25f;
                var axle = chassis.AddComponent<WheelJoint2D>();
                axle.connectedBody = wheel.AddComponent<Rigidbody2D>();
                axle.autoConfigureConnectedAnchor = false;
                axle.connectedAnchor = Vector2.zero;
                axle.suspension = new JointSuspension2D { angle = 90, frequency = 2, dampingRatio = 0.7f };
                return wheel;
            }
            var slid = Slider("Slid", 3000, 0);
            var slidTurned = Slider("SlidTurned", 3100, 90);
            var wheel = Wheel("Wheel", 3200, 0);
            var wheelTurned = Wheel("WheelTurned", 3300, 90);
            var from = new[] { slid.transform.position, slidTurned.transform.position, wheel.transform.position, wheelTurned.transform.position };
            yield return Step(50);
            var moved = new[] { slid.transform.position - from[0], slidTurned.transform.position - from[1], wheel.transform.position - from[2], wheelTurned.transform.position - from[3] };
            Debug.Log($"[measured] turned joints, Unity {Application.unityVersion}, over 50 steps: a slider at Angle 0 moved ({moved[0].x:F4}, {moved[0].y:F4}) unturned " +
                      $"and ({moved[1].x:F4}, {moved[1].y:F4}) turned 90 (its reference angle {slidTurned.referenceAngle:F2}); a wheel at suspension Angle 90 moved " +
                      $"({moved[2].x:F4}, {moved[2].y:F4}) under an unturned chassis and ({moved[3].x:F4}, {moved[3].y:F4}) under one turned 90");
            Assert.AreEqual(0, moved[0].y, 1e-3f, "an unturned slider at Angle 0 holds its box on the world's x");
            Assert.Less(moved[2].y, -0.01f, "an unturned chassis' wheel sags on its spring");
        }
    }
}
