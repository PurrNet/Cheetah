// When Unity's own PhysX sends OnCollisionStay and OnTriggerStay, and how many a step: objects made in a scene of the
// test's own, no runner and no simulation, stepped by Physics.Simulate at the project's tick (0.025 s, gravity 12),
// each script a Stays that counts what it is sent each step. Logged as [measured] lines, which run.mjs prints: for each
// object and message, the steps it was sent on as runs (`steps 3-41: 1 a step`), the step of its Enter and Exit, and the
// step its body fell asleep.
//
// - Crate: a box half a meter across dropped from 0.3 m onto a Floor (no Rigidbody), where it rests and falls asleep.
// - Pair: two boxes side by side, one body, dropped onto the floor: a Stay a pair of colliders.
// - Ball: a ball resting on the floor inside a Zone, a trigger of no Rigidbody: the Zone's script and the ball's hear
//   OnTriggerStay, the ball's OnCollisionStay of the floor too.
// - Woken: a crate like the first, pushed at step 200, after it slept: whether Stay comes again.
// - Kinematic: a kinematic body inside a Zone2, which never sleeps by itself.

using System.Collections;
using System.Collections.Generic;
using System.Linq;
using NUnit.Framework;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

namespace Yard.Tests
{
    public class StaysMeasured
    {
        // What a script is sent, a step at a time
        public class Stays : MonoBehaviour
        {
            public static int step;
            public static readonly SortedDictionary<string, SortedDictionary<int, int>> sent = new SortedDictionary<string, SortedDictionary<int, int>>();
            public Rigidbody body;

            void Count(string message, Component other)
            {
                var key = $"{name}.{message} of {other.name}";
                if (!sent.TryGetValue(key, out var steps)) sent[key] = steps = new SortedDictionary<int, int>();
                steps.TryGetValue(step, out var n);
                steps[step] = n + 1;
            }

            // After each Physics.Simulate (which runs no FixedUpdate)
            public void Slept()
            {
                if (body != null && body.IsSleeping()) Count("asleep", this);
            }

            void OnCollisionEnter(Collision c) => Count(nameof(OnCollisionEnter), c.collider);
            void OnCollisionStay(Collision c) => Count(nameof(OnCollisionStay), c.collider);
            void OnCollisionExit(Collision c) => Count(nameof(OnCollisionExit), c.collider);
            void OnTriggerEnter(Collider other) => Count(nameof(OnTriggerEnter), other);
            void OnTriggerStay(Collider other) => Count(nameof(OnTriggerStay), other);
            void OnTriggerExit(Collider other) => Count(nameof(OnTriggerExit), other);
        }

        // Runs of steps with the same count, `3-41: 1, 42: 2`
        public static string Runs(SortedDictionary<int, int> steps)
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

        static GameObject Made(string name, Vector3 at, bool heard = true)
        {
            var made = new GameObject(name);
            made.transform.localPosition = at;
            if (heard) made.AddComponent<Stays>();
            return made;
        }

        static BoxCollider Box(GameObject on, Vector3 size, bool trigger = false, Vector3 center = default)
        {
            var box = on.AddComponent<BoxCollider>();
            box.size = size;
            box.center = center;
            box.isTrigger = trigger;
            return box;
        }

        static Rigidbody Body(GameObject on)
        {
            var body = on.AddComponent<Rigidbody>();
            on.GetComponent<Stays>().body = body;
            return body;
        }

        [UnityTest]
        public IEnumerator WhenUnitySendsStay()
        {
            var before = (Physics.simulationMode, Physics.gravity);
            var scene = SceneManager.CreateScene("StaysMeasured");
            var was = SceneManager.GetActiveScene();
            SceneManager.SetActiveScene(scene);
            Stays.sent.Clear();
            try
            {
                Physics.gravity = new Vector3(0, -12, 0);
                Box(Made("Floor", new Vector3(0, -0.5f, 0)), new Vector3(100, 1, 100));

                var crate = Made("Crate", new Vector3(0, 0.55f, 0));
                Box(crate, new Vector3(0.5f, 0.5f, 0.5f));
                Body(crate);

                var pair = Made("Pair", new Vector3(5, 0.55f, 0));
                Box(pair, new Vector3(0.5f, 0.5f, 0.5f), false, new Vector3(-0.3f, 0, 0));
                Box(pair, new Vector3(0.5f, 0.5f, 0.5f), false, new Vector3(0.3f, 0, 0));
                Body(pair);

                Box(Made("Zone", new Vector3(10, 1, 0)), new Vector3(3, 2, 3), true);
                var ball = Made("Ball", new Vector3(10, 0.3f, 0));
                ball.AddComponent<SphereCollider>().radius = 0.25f;
                Body(ball);

                var woken = Made("Woken", new Vector3(15, 0.55f, 0));
                Box(woken, new Vector3(0.5f, 0.5f, 0.5f));
                var wokenBody = Body(woken);

                Box(Made("Zone2", new Vector3(20, 1, 0)), new Vector3(3, 2, 3), true);
                var kinematic = Made("Kinematic", new Vector3(20, 1, 0));
                Box(kinematic, new Vector3(0.5f, 0.5f, 0.5f));
                Body(kinematic).isKinematic = true;

                Physics.simulationMode = SimulationMode.Script;
                Physics.SyncTransforms();
                for (Stays.step = 1; Stays.step <= 400; Stays.step++)
                {
                    if (Stays.step == 300) wokenBody.linearVelocity = new Vector3(0.5f, 0, 0);
                    Physics.Simulate(0.025f);
                    foreach (var s in SceneObjects.All<Stays>()) s.Slept();
                    yield return null;
                }
                foreach (var (key, steps) in Stays.sent.Select(p => (p.Key, p.Value)))
                    Debug.Log($"[measured] 3D {key}: steps {Runs(steps)}");
                Assert.IsNotEmpty(Stays.sent, "Unity's physics sent the scripts something");
            }
            finally
            {
                Physics.simulationMode = before.simulationMode;
                Physics.gravity = before.gravity;
                SceneManager.SetActiveScene(was);
                SceneManager.UnloadSceneAsync(scene);
            }
        }
    }
}
