// Walker, made simulated by the port, played: the match takes each placed Walker's values from the Inspector (the
// prefab's speed 2.5 and steps 7, and the scene's own speed 4 for FastWalker), its Update runs once a tick, and plain
// C# reads the frame's values. Waits on the clock, as a batch editor runs thousands of frames a second.

using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Porter.Tests
{
    public class WalkTests
    {
        const string Scene = "Assets/Scenes/Port.unity";
        const float TickSeconds = 1f / Runners.TickRate;

        PurrRunner runner;
        GameObject walker, fast;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return SceneManager.LoadSceneAsync(Scene, LoadSceneMode.Single);
            walker = GameObject.Find("Walker");
            fast = GameObject.Find("FastWalker");
            Assert.IsNotNull(walker, "the scene has a Walker (Assets/Editor/Steps.cs, Make)");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the launch before this one made");
            yield return Until(() => Shown(walker) && Shown(fast), 30, "the match to show both walkers");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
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

        [UnityTest]
        public IEnumerator TheInspectorsValuesAreTheMatchs()
        {
            Assert.AreEqual(2.5f, walker.GetComponent<Walker>().speed, "the prefab's speed");
            Assert.AreEqual(4f, fast.GetComponent<Walker>().speed, "the scene's own speed");
            var from = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick - from >= 20, 20, "20 ticks");
            foreach (var (placed, speed) in new[] { (walker, 2.5f), (fast, 4f) })
            {
                var w = placed.GetComponent<Walker>();
                // Its steps counted on from the Inspector's 7, one a tick, each a step of speed × tick to the right. The
                // steps are this tick's (a whole number); the frame shows the place between the last tick's and this
                // one's (a float is blended), so it is between walked - 1 steps and walked
                var walked = w.steps - 7;
                Assert.GreaterOrEqual(walked, 20, $"{placed.name} took a step each tick, counted from 7: {w.steps} at tick {runner.packet.Tick}");
                var x = placed.transform.position.x;
                var step = speed * TickSeconds;
                Assert.That(x, Is.InRange(step * (walked - 1) - 1e-4f * walked, step * walked + 1e-4f * walked),
                    $"{placed.name} walked {walked} steps of {speed} × {TickSeconds}, the last of them shown as the frame blends it");
            }
        }
    }
}
