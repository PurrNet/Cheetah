// Which objects' scripts Unity's own 2D physics sends a touch's messages to, a child collider's among them: objects made
// in a scene of the test's own, no runner and no simulation, stepped by Physics2D.Simulate, each script a Heard2D that
// writes down what it is handed. Logged as [measured] lines, which run.mjs prints.
//
// - Carrier: a Rigidbody2D (no gravity, frozen) with a BoxCollider2D of its own; under it Blade (a BoxCollider2D), Arm
//   (no collider) with Fist (a BoxCollider2D) under it, and Sensor (a trigger); a ball falls on each, and through the
//   Sensor.
// - Ledge: no Rigidbody2D, a BoxCollider2D of its own; under it Step (a BoxCollider2D) and Gate (a trigger); and Bare
//   (no collider, no Rigidbody2D) with Shelf (a BoxCollider2D) under it; a ball on each, and through the Gate.
// - Sword: a Rigidbody2D falling, its own small BoxCollider2D beside a Dummy (no Rigidbody2D), its child Edge a trigger
//   that passes through the Dummy; Sword2 the same through Enemy, a frozen Rigidbody2D.
// - Walker: a Rigidbody2D with a BoxCollider2D of its own and Feet (a BoxCollider2D) under it, which lands on a Floor.
// At step 80 the balls and the walker are thrown off, for the exits.

using System.Collections;
using NUnit.Framework;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

namespace Yard2D.Tests
{
    public class ChildColliders2DMeasured
    {
        static GameObject Made(string name, Transform under, Vector2 at, bool heard = true)
        {
            var made = new GameObject(name);
            if (under != null) made.transform.SetParent(under, false);
            made.transform.localPosition = at;
            if (heard) made.AddComponent<Heard2D>();
            return made;
        }

        static BoxCollider2D Box(GameObject on, Vector2 size, bool trigger = false)
        {
            var box = on.AddComponent<BoxCollider2D>();
            box.size = size;
            box.isTrigger = trigger;
            return box;
        }

        static Rigidbody2D Body(GameObject on, bool frozen)
        {
            var body = on.AddComponent<Rigidbody2D>();
            if (frozen)
            {
                body.gravityScale = 0;
                body.constraints = RigidbodyConstraints2D.FreezeAll;
            }
            else
            {
                body.constraints = RigidbodyConstraints2D.FreezeRotation;
            }
            return body;
        }

        static Rigidbody2D Ball(string name, Vector2 at)
        {
            var ball = Made(name, null, at);
            ball.AddComponent<CircleCollider2D>().radius = 0.25f;
            return Body(ball, false);
        }

        [UnityTest]
        public IEnumerator WhoHearsATouch2D()
        {
            var before = Physics2D.simulationMode;
            var scene = SceneManager.CreateScene("ChildColliders2DMeasured");
            var was = SceneManager.GetActiveScene();
            SceneManager.SetActiveScene(scene);
            Heard2D.Clear();
            try
            {
                var ground = Made("Ground", null, new Vector2(30, -5.5f), false);
                Box(ground, new Vector2(400, 1));

                var carrier = Made("Carrier", null, new Vector2(0, 0));
                Body(carrier, true);
                Box(carrier, new Vector2(1, 0.5f));
                Box(Made("Blade", carrier.transform, new Vector2(4, 0)), new Vector2(1, 0.5f));
                var arm = Made("Arm", carrier.transform, new Vector2(8, 0));
                Box(Made("Fist", arm.transform, Vector2.zero), new Vector2(1, 0.5f));
                Box(Made("Sensor", carrier.transform, new Vector2(12, 0)), new Vector2(1, 0.5f), true);

                var ledge = Made("Ledge", null, new Vector2(20, 0));
                Box(ledge, new Vector2(1, 0.5f));
                Box(Made("Step", ledge.transform, new Vector2(4, 0)), new Vector2(1, 0.5f));
                Box(Made("Gate", ledge.transform, new Vector2(8, 0)), new Vector2(1, 0.5f), true);
                var bare = Made("Bare", null, new Vector2(32, 0));
                Box(Made("Shelf", bare.transform, Vector2.zero), new Vector2(1, 0.5f));

                var dummy = Made("Dummy", null, new Vector2(40, 0));
                Box(dummy, new Vector2(1, 0.5f));
                var sword = Made("Sword", null, new Vector2(42, 3));
                Body(sword, false);
                Box(sword, new Vector2(0.3f, 0.3f));
                Box(Made("Edge", sword.transform, new Vector2(-2, 0)), new Vector2(0.3f, 0.3f), true);
                var enemy = Made("Enemy", null, new Vector2(48, 0));
                Body(enemy, true);
                Box(enemy, new Vector2(1, 0.5f));
                var sword2 = Made("Sword2", null, new Vector2(50, 3));
                Body(sword2, false);
                Box(sword2, new Vector2(0.3f, 0.3f));
                Box(Made("Edge2", sword2.transform, new Vector2(-2, 0)), new Vector2(0.3f, 0.3f), true);

                var floor = Made("Floor", null, new Vector2(60, 0));
                Box(floor, new Vector2(4, 0.5f));
                var walker = Made("Walker", null, new Vector2(60, 2));
                var walkerBody = Body(walker, false);
                Box(walker, new Vector2(0.5f, 0.5f));
                Box(Made("Feet", walker.transform, new Vector2(0, -0.5f)), new Vector2(0.4f, 0.2f));

                var balls = new[]
                {
                    Ball("BallOnCarrier", new Vector2(0, 2)), Ball("BallOnBlade", new Vector2(4, 2)), Ball("BallOnFist", new Vector2(8, 2)),
                    Ball("BallThroughSensor", new Vector2(12, 2)), Ball("BallOnLedge", new Vector2(20, 2)), Ball("BallOnStep", new Vector2(24, 2)),
                    Ball("BallThroughGate", new Vector2(28, 2)), Ball("BallOnShelf", new Vector2(32, 2)),
                };

                Physics2D.simulationMode = SimulationMode2D.Script;
                Physics2D.SyncTransforms();
                for (Heard2D.step = 1; Heard2D.step <= 160; Heard2D.step++)
                {
                    if (Heard2D.step == 80)
                    {
                        foreach (var ball in balls) ball.linearVelocity = new Vector2(2, 6);
                        walkerBody.linearVelocity = new Vector2(4, 6);
                    }
                    Physics2D.Simulate(0.02f);
                    yield return null;
                }
                foreach (var line in Heard2D.lines) Debug.Log("[measured] 2D " + line);
                foreach (var stay in Heard2D.stays) Debug.Log($"[measured] 2D stays {stay.Key}: {stay.Value}");
                Assert.IsNotEmpty(Heard2D.lines, "Unity's 2D physics sent the scripts something");
            }
            finally
            {
                Physics2D.simulationMode = before;
                SceneManager.SetActiveScene(was);
                SceneManager.UnloadSceneAsync(scene);
            }
        }
    }
}
