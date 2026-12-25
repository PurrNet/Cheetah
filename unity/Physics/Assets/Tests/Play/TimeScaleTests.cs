// The match's own time scale, played in Unity:
// a pause menu's buttons are the Dropper's commands, Pause and Resume, which set `Time.timeScale` in the game's
// simulated code. Held against what plain Unity does with its own scale, measured in the same run: a plain script's
// Update runs every frame with `Time.deltaTime` 0 and its FixedUpdate not at all while Unity's scale is 0, and so do the
// Dropper's Update and FixedUpdate in each tick while the match's is 0. The kicked ball, going 2 meters a second along x,
// stays where it is to the bit while the match is paused (the Box3D package's step held, packages/box3d/held.inc), with
// its speed kept, and goes on from there once it's resumed. Unity's own scale is this machine's: the match goes on
// through it, and the match's pause leaves it as it was. A slow-motion slider's command, the Dropper's Slow, steps the
// match's FixedUpdate and its physics the scale's share of its ticks, as plain Unity's FixedUpdate runs at its own.

using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard.Tests
{
    // A plain script's frames, as Unity runs them
    public class PlainFrames : MonoBehaviour
    {
        public int updates, fixedUpdates;
        public float delta = -1;

        void Update()
        {
            updates += 1;
            delta = Time.deltaTime;
        }

        void FixedUpdate() => fixedUpdates += 1;
    }

    public class TimeScaleTests
    {
        const string Scene = "Assets/Scenes/Physics.unity";
        const float TickSeconds = 1f / Runners.TickRate;

        PurrRunner runner;
        GameObject dropper, kicked;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            Time.timeScale = 1;
            yield return SceneManager.LoadSceneAsync(Scene, LoadSceneMode.Single);
            dropper = GameObject.Find("Dropper");
            kicked = GameObject.Find("Kicked");
            Assert.IsNotNull(dropper, "the Physics scene has a Dropper (Assets/Editor/Setup.cs)");
            Assert.IsNotNull(kicked, "the Physics scene has a Kicked ball (Assets/Editor/Setup.cs)");
            foreach (var own in SceneObjects.All<UnityOnlyPhysics>()) own.gameObject.SetActive(false);
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(dropper) && Shown(kicked), 30, "the match to show the dropper and the kicked ball");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            Time.timeScale = 1;
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static bool Shown(GameObject item) => item.TryGetComponent<PurrEntity>(out var view) && view.showing;

        static PurrEntityId IdOf(GameObject item) => item.GetComponent<PurrEntity>().entity.id;

        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        IEnumerator Ticks(int count)
        {
            var from = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= from + count, 20, $"{count} ticks");
        }

        [UnityTest]
        public IEnumerator APauseByAButtonHoldsTheMatchAsUnitysOwnScaleHoldsUnity()
        {
            // Plain Unity, its own scale 0 for 20 frames: Update every frame with deltaTime 0, FixedUpdate none. The
            // match goes on through it: its ticks are by the unscaled clock
            var plain = new GameObject("Frames").AddComponent<PlainFrames>();
            yield return null;
            yield return null;
            Time.timeScale = 0;
            yield return null;
            int updated = plain.updates, stepped = plain.fixedUpdates;
            var tick = runner.packet.Tick;
            for (var i = 0; i < 20; i++) yield return null;
            int plainUpdates = plain.updates - updated, plainSteps = plain.fixedUpdates - stepped;
            var plainDelta = plain.delta;
            Assert.AreEqual(20, plainUpdates, "Unity at 0: Update every frame");
            Assert.AreEqual(0, plainSteps, "Unity at 0: no FixedUpdate");
            Assert.AreEqual(0f, plainDelta, "Unity at 0: Time.deltaTime 0 in Update");
            // Still at 0: the match's ticks go on
            yield return Until(() => runner.packet.Tick >= tick + 5, 10, "the match's ticks through Unity's own pause");
            Assert.AreEqual(0f, Time.timeScale, "Unity's own scale is still 0 as the match ticks");
            Assert.AreEqual(stepped, plain.fixedUpdates, "and Unity's own FixedUpdate still hasn't run");
            Debug.Log($"[measured] Unity at 0 for 20 frames: Update {plainUpdates}, FixedUpdate {plainSteps}, deltaTime {plainDelta}; the match ticked {runner.packet.Tick - tick} times while Unity's scale was 0, over {plain.updates - updated} frames");
            Time.timeScale = 1;
            Object.Destroy(plain.gameObject);

            // The match at 1: both sides every tick, each with the tick's length
            var counts = dropper.GetComponent<Dropper>();
            var kicker = kicked.GetComponent<Kicker>();
            yield return Until(() => counts.fixedUpdates > 3, 10, "the Dropper's FixedUpdate");
            yield return Ticks(2);
            Assert.AreEqual(TickSeconds, counts.frameDelta, 1e-7f, "Update's Time.deltaTime at 1 is the tick's length");
            Assert.AreEqual(TickSeconds, counts.fixedDelta, 1e-7f, "FixedUpdate's is the step's");

            // The ball sent along x, and then the pause button
            Assert.IsTrue(runner.SendCommand("Yard.Kicker_Kick", IdOf(kicked), new object[] { new Vector3(4, 0, 0) }));
            var from = kicked.transform.position;
            yield return Until(() => kicked.transform.position.x > from.x + 0.2f, 10, "the ball to go along x");
            Assert.IsTrue(runner.SendCommand("Yard.Dropper_Pause", IdOf(dropper), new object[0]));
            yield return Until(() => counts.frameDelta == 0, 10, "Update to read Time.deltaTime 0");
            yield return Ticks(2); // A frame shows two ticks blended: both of them paused from here on
            int frames = counts.updates, steps = counts.fixedUpdates;
            var held = kicked.transform.position;
            tick = runner.packet.Tick;
            yield return Ticks(20);
            var ticks = runner.packet.Tick - tick;
            Assert.AreEqual(steps, counts.fixedUpdates, "the match at 0: no FixedUpdate");
            Assert.AreEqual(ticks, counts.updates - frames, "the match at 0: Update every tick");
            Assert.AreEqual(0f, counts.frameDelta, "the match at 0: Time.deltaTime 0 in Update");
            Assert.AreEqual(held, kicked.transform.position, "the ball stays where it is while the match is paused");
            Assert.AreEqual(2f, kicker.velocity.x, 1e-4f, "with its speed kept");
            Assert.AreEqual(1f, Time.timeScale, "the match's pause isn't Unity's: Unity's own scale is as it was");
            Debug.Log($"[measured] the match at 0 for {ticks} ticks: Update {counts.updates - frames}, FixedUpdate {counts.fixedUpdates - steps}, deltaTime {counts.frameDelta}, the ball held at {held.x:F4}");

            // Resumed: on from where it was, both sides every tick again
            Assert.IsTrue(runner.SendCommand("Yard.Dropper_Resume", IdOf(dropper), new object[0]));
            yield return Until(() => counts.fixedUpdates > steps, 10, "FixedUpdate again");
            yield return Until(() => kicked.transform.position.x > held.x + 0.2f, 10, "the ball to go on along x");
            Assert.AreEqual(held.y, kicked.transform.position.y, 1e-3f, "along x alone");
            yield return Ticks(2);
            Assert.AreEqual(TickSeconds, counts.frameDelta, 1e-7f, "Update's Time.deltaTime at 1 again");
        }

        // Slow motion by a slider's command, at 0.5 and 0.3, against plain Unity's at the same scales in the same run.
        // Plain Unity's FixedUpdate runs the scale's share of the fixed steps its unscaled time holds: over 30 steps'
        // length (0.75 s), 15 at 0.5 and 9 at 0.3, one off where its frames fall about a step. The match's FixedUpdate
        // runs the scale's share of its ticks, worked out in the match (15 and 9 of 30), and its Box3D
        // step with it: the kicked ball goes 0.025 m a step at 1 m/s, so its way over the stretch is its steps' (two off
        // for the frame's blend of two ticks at each end). The tolerance of one step each: where the stretch begins and
        // ends among the steps
        [UnityTest]
        public IEnumerator SlowMotionByASliderStepsAsUnitysOwnSlowMotion()
        {
            var counts = dropper.GetComponent<Dropper>();
            var plain = new GameObject("Frames").AddComponent<PlainFrames>();
            var kicker = kicked.GetComponent<Kicker>();
            yield return Until(() => counts.fixedUpdates > 3, 10, "the Dropper's FixedUpdate");
            // A meter a second along x, which keeps it clear of the scene's other things for the test's few seconds
            Assert.IsTrue(runner.SendCommand("Yard.Kicker_Kick", IdOf(kicked), new object[] { new Vector3(2, 0, 0) }));
            var started = kicked.transform.position;
            yield return Until(() => kicked.transform.position.x > started.x + 0.1f, 10, "the ball to go along x");
            yield return Ticks(2);
            var speed = kicker.velocity.x;
            Assert.AreEqual(1f, speed, 1e-4f, "2 at once over 2 kilograms");
            foreach (var scale in new[] { 0.5f, 0.3f })
            {
                // Plain Unity: its own scale for 30 steps' length of unscaled time
                Time.timeScale = scale;
                yield return null;
                int stepped = plain.fixedUpdates;
                var began = Time.unscaledTime;
                while (Time.unscaledTime - began < 30 * Time.fixedDeltaTime)
                    yield return null;
                int unity = plain.fixedUpdates - stepped;
                Time.timeScale = 1;
                Assert.AreEqual(30 * scale, unity, 1.01f, $"plain Unity at {scale}: the scale's share of 30 steps");

                // The match: the slider's command, then 30 ticks at it
                Assert.IsTrue(runner.SendCommand("Yard.Dropper_Slow", IdOf(dropper), new object[] { scale }));
                yield return Until(() => Mathf.Abs(counts.frameDelta - scale * TickSeconds) < 1e-6f, 10, $"Update to read Time.deltaTime at {scale}");
                yield return Ticks(2); // A frame shows two ticks blended: both of them at the scale from here on
                int steps = counts.fixedUpdates, frames = counts.updates;
                var tick = runner.packet.Tick;
                var from = kicked.transform.position.x;
                yield return Ticks(30);
                int ticks = (int)(runner.packet.Tick - tick), matched = counts.fixedUpdates - steps;
                float went = kicked.transform.position.x - from;
                Assert.AreEqual(ticks, counts.updates - frames, $"the match at {scale}: Update every tick");
                Assert.AreEqual(ticks * scale, matched, 1.01f, $"the match at {scale}: the scale's share of its ticks");
                Assert.AreEqual(unity * ticks / 30f, matched, 2.01f, $"the match at {scale} steps as plain Unity does");
                Assert.AreEqual(scale * TickSeconds, counts.frameDelta, 1e-6f, $"Update's Time.deltaTime at {scale}");
                Assert.AreEqual(TickSeconds, counts.fixedDelta, 1e-7f, "FixedUpdate's is the step's whole length");
                Assert.AreEqual(matched * speed * TickSeconds, went, 2 * speed * TickSeconds + 1e-3f, $"the ball at {scale} goes its steps' way");
                Debug.Log($"[measured] slow motion at {scale}: plain Unity's FixedUpdate {unity} in 30 steps' length; the match's {matched} in {ticks} ticks, Update {counts.updates - frames}, the ball {went:F4} m");
                Assert.IsTrue(runner.SendCommand("Yard.Dropper_Resume", IdOf(dropper), new object[0]));
                yield return Until(() => Mathf.Abs(counts.frameDelta - TickSeconds) < 1e-6f, 10, "the match at 1 again");
            }
            Object.Destroy(plain.gameObject);
        }
    }
}
