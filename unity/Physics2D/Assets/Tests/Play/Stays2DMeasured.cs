// When Unity's own 2D physics sends OnCollisionStay2D and OnTriggerStay2D, and how many a step: objects made in a scene
// of the test's own, no runner and no simulation, stepped by Physics2D.Simulate at the project's tick (0.025 s, gravity
// 12), each script a Stays2D that counts what it is sent each step. Logged as [measured] lines, which run.mjs prints:
// for each object and message, the steps it was sent on as runs (`3-41: 1`), and the steps its body was asleep.
//
// - Crate: a box half a meter across dropped from 0.3 m onto a Floor (no Rigidbody2D), where it rests and falls asleep.
// - Pair: two boxes side by side, one body, on the floor: a Stay a pair of colliders.
// - Ball: a circle resting on the floor inside a Zone, a trigger of no Rigidbody2D: the Zone's script and the ball's
//   hear OnTriggerStay2D, the ball's OnCollisionStay2D of the floor too.
// - Woken: a crate like the first, pushed at step 300, after it slept: whether Stay comes again.
// - Kinematic: a kinematic body inside a Zone2.

using System.Collections;
using System.Collections.Generic;
using System.Linq;
using NUnit.Framework;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

namespace Yard2D.Tests
{
    public class Stays2DMeasured
    {
        // What a script is sent, a step at a time
        public class Stays2D : MonoBehaviour
        {
            public static int step;
            public static readonly SortedDictionary<string, SortedDictionary<int, int>> sent = new SortedDictionary<string, SortedDictionary<int, int>>();
            public Rigidbody2D body;

            public void Count(string message, Component other)
            {
                var key = $"{name}.{message} of {other.name}";
                if (!sent.TryGetValue(key, out var steps)) sent[key] = steps = new SortedDictionary<int, int>();
                steps.TryGetValue(step, out var n);
                steps[step] = n + 1;
            }

            void OnCollisionEnter2D(Collision2D c) => Count(nameof(OnCollisionEnter2D), c.collider);
            void OnCollisionStay2D(Collision2D c) => Count(nameof(OnCollisionStay2D), c.collider);
            void OnCollisionExit2D(Collision2D c) => Count(nameof(OnCollisionExit2D), c.collider);
            void OnTriggerEnter2D(Collider2D other) => Count(nameof(OnTriggerEnter2D), other);
            void OnTriggerStay2D(Collider2D other) => Count(nameof(OnTriggerStay2D), other);
            void OnTriggerExit2D(Collider2D other) => Count(nameof(OnTriggerExit2D), other);
        }

        // Runs of steps with the same count, `3-41: 1, 42: 2`
        static string Runs(SortedDictionary<int, int> steps)
        {
            var runs = new List<string>();
            int start = -1, last = -1, count = 0;
            foreach (var (s, n) in steps.Select(p => (p.Key, p.Value)))
            {
                if (start >= 0 && s == last + 1 && n == count)
                {
                    last = s;
                    continue;
                }
                if (start >= 0) runs.Add((start == last ? $"{start}" : $"{start}-{last}") + $": {count}");
                start = last = s;
                count = n;
            }
            if (start >= 0) runs.Add((start == last ? $"{start}" : $"{start}-{last}") + $": {count}");
            return string.Join(", ", runs);
        }

        // The scene a test made, which goes before the next test begins: an unload left on its way out ends a frame or
        // more into the next test (more on a busy machine), its objects there until it does
        Scene madeScene;

        [UnityTearDown]
        public IEnumerator UnloadTheScene()
        {
            if (madeScene.IsValid() && madeScene.isLoaded) yield return SceneManager.UnloadSceneAsync(madeScene);
            madeScene = default;
        }

        static GameObject Made(string name, Vector3 at, bool heard = true)
        {
            var made = new GameObject(name);
            made.transform.localPosition = at;
            if (heard) made.AddComponent<Stays2D>();
            return made;
        }

        static BoxCollider2D Box(GameObject on, Vector2 size, bool trigger = false, Vector2 offset = default)
        {
            var box = on.AddComponent<BoxCollider2D>();
            box.size = size;
            box.offset = offset;
            box.isTrigger = trigger;
            return box;
        }

        static Rigidbody2D Body(GameObject on)
        {
            var body = on.AddComponent<Rigidbody2D>();
            if (on.TryGetComponent<Stays2D>(out var stays)) stays.body = body;
            return body;
        }

        [UnityTest]
        public IEnumerator WhenUnitySendsStay2D()
        {
            var before = (Physics2D.simulationMode, Physics2D.gravity);
            var scene = madeScene = SceneManager.CreateScene("Stays2DMeasured");
            var was = SceneManager.GetActiveScene();
            SceneManager.SetActiveScene(scene);
            Stays2D.sent.Clear();
            try
            {
                Physics2D.gravity = new Vector2(0, -12);
                Box(Made("Floor", new Vector3(0, -0.5f, 0)), new Vector2(100, 1));

                var crate = Made("Crate", new Vector3(0, 0.55f, 0));
                Box(crate, new Vector2(0.5f, 0.5f));
                Body(crate);

                var pair = Made("Pair", new Vector3(5, 0.55f, 0));
                Box(pair, new Vector2(0.5f, 0.5f), false, new Vector2(-0.3f, 0));
                Box(pair, new Vector2(0.5f, 0.5f), false, new Vector2(0.3f, 0));
                Body(pair);

                Box(Made("Zone", new Vector3(10, 1, 0)), new Vector2(3, 2), true);
                var ball = Made("Ball", new Vector3(10, 0.3f, 0));
                ball.AddComponent<CircleCollider2D>().radius = 0.25f;
                Body(ball);

                var woken = Made("Woken", new Vector3(15, 0.55f, 0));
                Box(woken, new Vector2(0.5f, 0.5f));
                var wokenBody = Body(woken);

                Box(Made("Zone2", new Vector3(20, 1, 0)), new Vector2(3, 2), true);
                var kinematic = Made("Kinematic", new Vector3(20, 1, 0));
                Box(kinematic, new Vector2(0.5f, 0.5f));
                Body(kinematic).bodyType = RigidbodyType2D.Kinematic;

                var bodies = scene.GetRootGameObjects().SelectMany(root => root.GetComponentsInChildren<Stays2D>()).Where(s => s.body != null).ToArray();
                Physics2D.simulationMode = SimulationMode2D.Script;
                Physics2D.SyncTransforms();
                for (Stays2D.step = 1; Stays2D.step <= 400; Stays2D.step++)
                {
                    if (Stays2D.step == 300) wokenBody.linearVelocity = new Vector2(0.5f, 0);
                    Physics2D.Simulate(0.025f);
                    foreach (var s in bodies)
                        if (s.body.IsSleeping()) s.Count("asleep", s);
                    yield return null;
                }
                foreach (var (key, steps) in Stays2D.sent.Select(p => (p.Key, p.Value)))
                    Debug.Log($"[measured] 2D {key}: steps {Runs(steps)}");
                Assert.IsNotEmpty(Stays2D.sent, "Unity's physics sent the scripts something");
            }
            finally
            {
                Physics2D.simulationMode = before.simulationMode;
                Physics2D.gravity = before.gravity;
                SceneManager.SetActiveScene(was);
            }
        }

        // A one-way platform turned under a crate at rest on it: a PlatformEffector2D
        // with a surface arc of 180 facing up, a crate that comes to rest and sleeps on it, and at step 200 the effector's
        // rotationalOffset set to 180 (one-way the other way). Whether the crate falls through, and when; a second crate
        // the same but still awake (pushed sideways each step) as the platform turns; and a third whose platform is turned
        // by its surfaceArc going to 0.
        [UnityTest]
        public IEnumerator AOneWayPlatformTurnedUnderACrate()
        {
            var before = (Physics2D.simulationMode, Physics2D.gravity);
            var scene = madeScene = SceneManager.CreateScene("Turned2DMeasured");
            var was = SceneManager.GetActiveScene();
            SceneManager.SetActiveScene(scene);
            Stays2D.sent.Clear();
            try
            {
                Physics2D.gravity = new Vector2(0, -12);
                var platforms = new List<PlatformEffector2D>();
                var crates = new List<Rigidbody2D>();
                foreach (var (name, x) in new[] { ("Asleep", 0f), ("Awake", 5f), ("Arc", 10f) })
                {
                    var platform = Made(name + "Platform", new Vector3(x, -0.1f, 0), false);
                    Box(platform, new Vector2(3, 0.2f)).usedByEffector = true;
                    var effector = platform.AddComponent<PlatformEffector2D>();
                    effector.surfaceArc = 180;
                    platforms.Add(effector);
                    var crate = Made(name + "Crate", new Vector3(x, 0.3f, 0));
                    Box(crate, new Vector2(0.5f, 0.5f));
                    crates.Add(Body(crate));
                }
                Physics2D.simulationMode = SimulationMode2D.Script;
                Physics2D.SyncTransforms();
                var log = new List<string>();
                for (var step = 1; step <= 300; step++)
                {
                    if (step >= 150) crates[1].AddForce(new Vector2(step % 2 == 0 ? 2 : -2, 0));
                    if (step == 200)
                    {
                        log.Add($"before the turn: asleep {crates[0].IsSleeping()} {crates[1].IsSleeping()} {crates[2].IsSleeping()}, y {crates[0].position.y:0.000} {crates[1].position.y:0.000} {crates[2].position.y:0.000}");
                        platforms[0].rotationalOffset = 180;
                        platforms[1].rotationalOffset = 180;
                        platforms[2].surfaceArc = 0;
                    }
                    Physics2D.Simulate(0.025f);
                    if (step == 201 || step == 202 || step == 205 || step == 220 || step == 300)
                        log.Add($"step {step}: asleep {crates[0].IsSleeping()} {crates[1].IsSleeping()} {crates[2].IsSleeping()}, y {crates[0].position.y:0.000} {crates[1].position.y:0.000} {crates[2].position.y:0.000}");
                    yield return null;
                }
                foreach (var line in log) Debug.Log("[measured] 2D turned " + line);
                Assert.IsNotEmpty(log);
            }
            finally
            {
                Physics2D.simulationMode = before.simulationMode;
                Physics2D.gravity = before.gravity;
                SceneManager.SetActiveScene(was);
            }
        }
    }
}
