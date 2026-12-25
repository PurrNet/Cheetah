// Which objects' scripts Unity's own PhysX sends a touch's messages to, a child collider's among them: objects made in
// a scene of the test's own, no runner and no simulation, stepped by Physics.Simulate, each script a Heard that writes
// down what it is handed. Logged as [measured] lines, which run.mjs prints.
//
// - Carrier: a Rigidbody (no gravity, frozen) with a BoxCollider of its own; under it Blade (a BoxCollider), Arm (no
//   collider) with Fist (a BoxCollider) under it, and Sensor (a trigger); a ball falls on each, and through the Sensor.
// - Ledge: no Rigidbody, a BoxCollider of its own; under it Step (a BoxCollider) and Gate (a trigger); and Bare (no
//   collider, no Rigidbody) with Shelf (a BoxCollider) under it; a ball on each, and through the Gate.
// - Sword: a Rigidbody falling, its own small BoxCollider beside a Dummy (no Rigidbody), its child Edge a trigger that
//   passes through the Dummy; Sword2 the same through Enemy, a frozen Rigidbody.
// - Pin: a Rigidbody falling, its own small BoxCollider beside a Zone (a trigger of its own, no Rigidbody), its child
//   Tip a solid BoxCollider that passes through the Zone.
// - Walker: a Rigidbody with a BoxCollider of its own and Feet (a BoxCollider) under it, which lands on a Floor.
// At step 80 the balls and the walker are thrown off, for the exits.

using System.Collections;
using NUnit.Framework;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

namespace Yard.Tests
{
    public class ChildCollidersMeasured
    {
        static GameObject Made(string name, Transform under, Vector3 at, bool heard = true)
        {
            var made = new GameObject(name);
            if (under != null) made.transform.SetParent(under, false);
            made.transform.localPosition = at;
            if (heard) made.AddComponent<Heard>();
            return made;
        }

        static BoxCollider Box(GameObject on, Vector3 size, bool trigger = false)
        {
            var box = on.AddComponent<BoxCollider>();
            box.size = size;
            box.isTrigger = trigger;
            return box;
        }

        static Rigidbody Body(GameObject on, bool frozen)
        {
            var body = on.AddComponent<Rigidbody>();
            if (frozen)
            {
                body.useGravity = false;
                body.constraints = RigidbodyConstraints.FreezeAll;
            }
            else
            {
                body.constraints = RigidbodyConstraints.FreezeRotation;
            }
            return body;
        }

        static Rigidbody Ball(string name, Vector3 at)
        {
            var ball = Made(name, null, at);
            ball.AddComponent<SphereCollider>().radius = 0.25f;
            return Body(ball, false);
        }

        [UnityTest]
        public IEnumerator WhoHearsATouch()
        {
            var before = Physics.simulationMode;
            var scene = SceneManager.CreateScene("ChildCollidersMeasured");
            var was = SceneManager.GetActiveScene();
            SceneManager.SetActiveScene(scene);
            Heard.Clear();
            try
            {
                var ground = Made("Ground", null, new Vector3(0, -5.5f, 0), false);
                Box(ground, new Vector3(200, 1, 200));

                var carrier = Made("Carrier", null, new Vector3(0, 0, 0));
                Body(carrier, true);
                Box(carrier, new Vector3(1, 0.5f, 1));
                Box(Made("Blade", carrier.transform, new Vector3(3, 0, 0)), new Vector3(1, 0.5f, 1));
                var arm = Made("Arm", carrier.transform, new Vector3(6, 0, 0));
                Box(Made("Fist", arm.transform, Vector3.zero), new Vector3(1, 0.5f, 1));
                Box(Made("Sensor", carrier.transform, new Vector3(9, 0, 0)), new Vector3(1, 0.5f, 1), true);

                var ledge = Made("Ledge", null, new Vector3(0, 0, 10));
                Box(ledge, new Vector3(1, 0.5f, 1));
                Box(Made("Step", ledge.transform, new Vector3(3, 0, 0)), new Vector3(1, 0.5f, 1));
                Box(Made("Gate", ledge.transform, new Vector3(6, 0, 0)), new Vector3(1, 0.5f, 1), true);
                var bare = Made("Bare", null, new Vector3(9, 0, 10));
                Box(Made("Shelf", bare.transform, Vector3.zero), new Vector3(1, 0.5f, 1));

                var dummy = Made("Dummy", null, new Vector3(0, 0, 20));
                Box(dummy, new Vector3(1, 0.5f, 1));
                var sword = Made("Sword", null, new Vector3(2, 3, 20));
                Body(sword, false);
                Box(sword, new Vector3(0.3f, 0.3f, 0.3f));
                Box(Made("Edge", sword.transform, new Vector3(-2, 0, 0)), new Vector3(0.3f, 0.3f, 0.3f), true);
                var enemy = Made("Enemy", null, new Vector3(6, 0, 20));
                Body(enemy, true);
                Box(enemy, new Vector3(1, 0.5f, 1));
                var sword2 = Made("Sword2", null, new Vector3(8, 3, 20));
                Body(sword2, false);
                Box(sword2, new Vector3(0.3f, 0.3f, 0.3f));
                Box(Made("Edge2", sword2.transform, new Vector3(-2, 0, 0)), new Vector3(0.3f, 0.3f, 0.3f), true);

                // A solid child collider of a falling body, through a trigger of a static object's own
                var zone = Made("Zone", null, new Vector3(0, 0, 40));
                Box(zone, new Vector3(1, 0.5f, 1), true);
                var pin = Made("Pin", null, new Vector3(2, 3, 40));
                Body(pin, false);
                Box(pin, new Vector3(0.3f, 0.3f, 0.3f));
                Box(Made("Tip", pin.transform, new Vector3(-2, 0, 0)), new Vector3(0.3f, 0.3f, 0.3f));

                var floor = Made("Floor", null, new Vector3(0, 0, 30));
                Box(floor, new Vector3(4, 0.5f, 4));
                var walker = Made("Walker", null, new Vector3(0, 2, 30));
                var walkerBody = Body(walker, false);
                Box(walker, new Vector3(0.5f, 0.5f, 0.5f));
                Box(Made("Feet", walker.transform, new Vector3(0, -0.5f, 0)), new Vector3(0.4f, 0.2f, 0.4f));

                var balls = new[]
                {
                    Ball("BallOnCarrier", new Vector3(0, 2, 0)), Ball("BallOnBlade", new Vector3(3, 2, 0)), Ball("BallOnFist", new Vector3(6, 2, 0)),
                    Ball("BallThroughSensor", new Vector3(9, 2, 0)), Ball("BallOnLedge", new Vector3(0, 2, 10)), Ball("BallOnStep", new Vector3(3, 2, 10)),
                    Ball("BallThroughGate", new Vector3(6, 2, 10)), Ball("BallOnShelf", new Vector3(9, 2, 10)),
                };

                Physics.simulationMode = SimulationMode.Script;
                Physics.SyncTransforms();
                for (Heard.step = 1; Heard.step <= 160; Heard.step++)
                {
                    if (Heard.step == 80)
                    {
                        foreach (var ball in balls) ball.linearVelocity = new Vector3(0, 6, 4);
                        walkerBody.linearVelocity = new Vector3(0, 6, 4);
                    }
                    Physics.Simulate(0.02f);
                    yield return null;
                }
                foreach (var line in Heard.lines) Debug.Log("[measured] 3D " + line);
                foreach (var stay in Heard.stays) Debug.Log($"[measured] 3D stays {stay.Key}: {stay.Value}");
                Assert.IsNotEmpty(Heard.lines, "Unity's physics sent the scripts something");
            }
            finally
            {
                Physics.simulationMode = before;
                SceneManager.SetActiveScene(was);
                SceneManager.UnloadSceneAsync(scene);
            }
        }
    }
}
