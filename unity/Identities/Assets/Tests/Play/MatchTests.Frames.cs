// A frame pays for what changed and no more, proven in a match: a
// class nothing of which changed since its fields were last stored isn't gone through, whatever is spawned and
// destroyed around it; every frame its fields are still the packet's, through each way it starts and stops
// changing; a list that holds the frame's elements already isn't written; and Unity is asked for the joysticks'
// names as a game starts and when told the devices may have changed, and in no other frame.

using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.TestTools;
using Debug = UnityEngine.Debug;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public partial class MatchTests
    {
        // Frames go by until none of them went through `type`'s instances for `seconds` and fifty frames: a class
        // that changed frame after frame is left uncompared for thirty frames before it is looked at again
        // (PurrIdentities.Resting), and a batch editor runs many frames a tick. `each` runs every frame.
        IEnumerator Quiet(Type type, float seconds, string what, Action each = null)
        {
            var fills = PurrIdentities.Fills(type);
            Assert.GreaterOrEqual(fills, 1, $"the frame's pass went through {type.Name} at least once");
            var started = Time.realtimeSinceStartup;
            var since = started;
            var frames = 0;
            while (frames < 50 || Time.realtimeSinceStartup - since < seconds)
            {
                yield return null;
                each?.Invoke();
                var now = PurrIdentities.Fills(type);
                if (now != fills)
                {
                    fills = now;
                    frames = 0;
                    since = Time.realtimeSinceStartup;
                }
                else frames++;
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"Waited 20 seconds for {what}: {type.Name} was gone through {now} times and still is");
            }
        }

        [UnityTest]
        public IEnumerator AClassNothingChangedInIsNotGoneThrough()
        {
            var health = patient.GetComponent<Health>();
            var probe = patient.GetComponent<Probe>();
            // Every frame of this test, whatever the pass did: the field is what the frame's packet has
            Action theFrames = () =>
            {
                var has = IntOf(patient, "Identities.Health", "value");
                if (has != int.MinValue) Assert.AreEqual(has, health.value, "the field is the frame's value");
            };
            // The Patient recovers a point a tick up to 100, and then nothing of any Health changes
            yield return Until(() =>
            {
                theFrames();
                return IntOf(patient, "Identities.Health", "value") == 100;
            }, 20, "the Patient to recover");
            yield return Quiet(typeof(Health), 0.3f, "Health to be left alone once nothing of it changes", theFrames);
            var fills = PurrIdentities.Fills(typeof(Health));
            Assert.AreEqual(100, health.value);
            Assert.AreEqual(100, probe.health, "the game's own Update reads it as it stands");

            // What plain C# itself writes into a field the simulation owns stands while the simulation's own values of
            // the class stay as they are, and is the simulation's again with the first that changes
            health.value = 7;
            for (var i = 0; i < 20; i++) yield return null;
            Assert.AreEqual(7, health.value, "nothing of Health changed in the match, so nothing was stored over it");
            Assert.AreEqual(fills, PurrIdentities.Fills(typeof(Health)));
            health.Poison();
            var started = Time.realtimeSinceStartup;
            while (true)
            {
                yield return null;
                var has = IntOf(patient, "Identities.Health", "value");
                if (has == 100)
                {
                    // Poisoned or not yet, no Health's value has changed: a Poisoned gained is another class's
                    if (Time.realtimeSinceStartup - started > 15) Assert.Fail("Waited 15 seconds for the Patient's health to fall");
                    continue;
                }
                Assert.AreEqual(has, health.value, "the first frame whose packet has another value stores it");
                break;
            }
            Assert.Greater(PurrIdentities.Fills(typeof(Health)), fills);

            // Falling a point a tick, and then recovering one: every frame's value, in this assembly's reading and in
            // the game's own Update. A frame between two ticks has the last one's bytes and goes through nothing.
            var changes = 0;
            var last = health.value;
            var frames = 0;
            fills = PurrIdentities.Fills(typeof(Health));
            started = Time.realtimeSinceStartup;
            while (changes < 8)
            {
                yield return null;
                frames++;
                theFrames();
                Assert.AreEqual(health.value, probe.health, "the game's own Update read the frame's value");
                if (health.value != last) changes++;
                last = health.value;
                if (Time.realtimeSinceStartup - started > 15) Assert.Fail($"Waited 15 seconds for the Patient's health to fall eight times: it is {last}");
            }
            var went = PurrIdentities.Fills(typeof(Health)) - fills;
            Assert.GreaterOrEqual(went, 8, "each tick's value was stored");
            Debug.Log($"[measured] a class whose values change once a tick, Unity {Application.unityVersion}: gone through in {went} of {frames} frames while its value changed {changes} times");
            health.Cure();
            yield return Until(() =>
            {
                theFrames();
                return IntOf(patient, "Identities.Health", "value") == 100;
            }, 20, "the Patient to recover again");
            yield return Quiet(typeof(Health), 0.3f, "Health to be left alone again", theFrames);
            Assert.AreEqual(100, health.value);
        }

        [UnityTest]
        public IEnumerator AClassIsNotGoneThroughForWhatIsSpawnedAroundIt()
        {
            yield return TheScout();
            var shooter = launcher.GetComponent<Launcher>();
            var health = patient.GetComponent<Health>();
            // A Poisoned has no field: the frame goes through the class for which entities have it, which is the
            // Patient alone from here on, whatever is made and destroyed around it, though each ball made or
            // destroyed moves which object shows which of the packet's entities
            health.Poison();
            yield return Until(() => patient.GetComponent<Poisoned>() != null, 10, "the Patient's object to get a Poisoned");
            yield return Quiet(typeof(Poisoned), 0.2f, "Poisoned to be left alone");
            var poisoned = PurrIdentities.Fills(typeof(Poisoned));
            var healths = PurrIdentities.Fills(typeof(Health));
            for (var i = 0; i < 16; i++) shooter.Fire(new Vector3(i - 7.5f, 0, 4));
            var most = 0;
            yield return Until(() =>
            {
                most = Math.Max(most, SceneObjects.All<Ball>().Length);
                Assert.AreSame(shooter, scout.watched, "the Scout's reference is the Launcher's object throughout");
                Assert.AreSame(shooter, lookout.launcherOfEntity);
                return most >= 16 && IntOf(launcher, "Identities.Launcher", "fired") == 16;
            }, 10, "the match to count sixteen shots and their balls to fly");
            // The Launcher's own count of its shots is a value of its row, which it was gone through for; from the
            // last shot on nothing of it changes, as the balls come home and are destroyed
            yield return null;
            var fills = PurrIdentities.Fills(typeof(Launcher));
            Assert.GreaterOrEqual(fills, 1, "the frame's pass goes through the Launcher");
            yield return Until(() =>
            {
                Assert.AreSame(shooter, scout.watched);
                return SceneObjects.All<Ball>().Length == 0;
            }, 20, "the balls to come home");
            Assert.AreEqual(fills, PurrIdentities.Fills(typeof(Launcher)), "the Launcher was gone through for no ball destroyed");
            Assert.AreEqual(poisoned, PurrIdentities.Fills(typeof(Poisoned)), "Poisoned was gone through for no ball made or destroyed");
            // ...where a class the balls have (each ball's Core is a Health) was, as its rows came and went
            Assert.Greater(PurrIdentities.Fills(typeof(Health)), healths);
            Assert.IsTrue(patient.GetComponent<Poisoned>().enabled);
            Assert.AreSame(shooter, scout.known[0]);
            Assert.AreSame(shooter, scout.last.of);
            health.Cure();
            yield return Until(() => patient.GetComponent<Poisoned>() == null, 10, "the Patient's Poisoned to be gone");

            // With the match paused nothing of any class changes, balls in flight or not: the pass goes through none
            for (var i = 0; i < 16; i++) shooter.Fire(new Vector3(i - 7.5f, 1, 4));
            yield return Until(() => SceneObjects.All<Ball>().Length >= 16, 10, "sixteen balls in flight");
            PurrIdentities.TimedTicks = 0;
            PurrIdentities.TimedPasses = 0;
            PurrIdentities.Timed = true;
            for (var i = 0; i < 100; i++) yield return null;
            PurrIdentities.Timed = false;
            var flying = PurrIdentities.TimedTicks * 1e6 / Stopwatch.Frequency / Math.Max(1, PurrIdentities.TimedPasses);
            var balls = SceneObjects.All<Ball>().Length;
            if (!runner.Pause()) Assert.Ignore("this match can't be paused, so a frame nothing changed in can't be made");
            var instances = PurrIdentities.Listed(out var classes);
            yield return Quiet(typeof(Ball), 0.2f, "the balls to be left alone while the match is paused");
            yield return Quiet(typeof(Mover), 0.2f, "their Movers to be left alone while the match is paused");
            yield return Quiet(typeof(Health), 0.2f, "each Health to be left alone while the match is paused");
            // (The Scout's view counts the seconds it is shown for in a [Local] field, paused or not: its own fill
            // goes on, and is the pass's cost here)
            var paused = new[] { typeof(Ball), typeof(Mover), typeof(Health), typeof(Launcher) };
            var before = Array.ConvertAll(paused, PurrIdentities.Fills);
            var scouts = PurrIdentities.Fills(typeof(Scout));
            PurrIdentities.TimedTicks = 0;
            PurrIdentities.TimedPasses = 0;
            PurrIdentities.Timed = true;
            for (var i = 0; i < 200; i++) yield return null;
            PurrIdentities.Timed = false;
            var still = PurrIdentities.TimedTicks * 1e6 / Stopwatch.Frequency / Math.Max(1, PurrIdentities.TimedPasses);
            CollectionAssert.AreEqual(before, Array.ConvertAll(paused, PurrIdentities.Fills), "a ball, a Mover, a Health or the Launcher was gone through in 200 frames of a paused match");
            Debug.Log($"[measured] the frame's pass over the simulated classes with the match paused, Unity {Application.unityVersion}: {still:F2} microseconds a frame on average over {PurrIdentities.TimedPasses} frames, " +
                      $"{instances} instances of {classes} classes listed, the Scout gone through {PurrIdentities.Fills(typeof(Scout)) - scouts} times and no other; {flying:F1} with the match running just before, {balls} balls in flight at its end");
            Assert.IsTrue(runner.Resume(), "the match goes on");
            yield return Until(() => SceneObjects.All<Ball>().Length == 0, 20, "the balls to come home once the match goes on");
        }

        [UnityTest]
        public IEnumerator InventoryFollowsTheMatchInPlace()
        {
            yield return TheScout();
            scout.Trade(7, 3, "café");
            scout.Trade(4, 1, "boots");
            yield return Until(() => scout.log.Count == 2, 10, "the inventory to arrive");
            var log = scout.log;
            var stock = scout.stock;
            var discovered = scout.discovered;
            CollectionAssert.AreEqual(new[] { "café", "boots" }, log);
            Assert.AreEqual(3, stock[7]);
            Assert.AreEqual(1, stock[4]);
            CollectionAssert.AreEquivalent(new[] { 7, 4 }, discovered);
            var first = log[0];
            scout.Trade(7, 8, "more");
            scout.Trade(4, 0, "sold");
            yield return Until(() => log.Count == 4, 10, "the sale to reach the original list");
            Assert.AreSame(first, log[0]);
            Assert.AreEqual(8, stock[7]);
            Assert.IsFalse(stock.ContainsKey(4));
            CollectionAssert.AreEquivalent(new[] { 7 }, discovered);
            // More of them, as what a frame costs must not grow with what is held
            for (var item = 10; item < 20; item++) scout.Trade(item, item, "more");
            yield return Until(() => log.Count == 14, 10, "the rest to arrive");
            if (Allocations.Find())
            {
                yield return Measured(100, i => { });
                Allocations.Done();
                Assert.AreEqual(0, measuredAllocated, "steady frames with a populated inventory" + measuredApart);
            }
            scout.Trade(0, 0, "");
            yield return Until(() => log.Count == 0, 10, "the inventory to clear");
            Assert.AreSame(log, scout.log);
            Assert.AreSame(stock, scout.stock);
            Assert.AreSame(discovered, scout.discovered);
            Assert.IsEmpty(stock);
            Assert.IsEmpty(discovered);
        }

        [UnityTest]
        public IEnumerator AListThatHoldsTheFramesElementsIsNotWritten()
        {
            yield return TheScout();
            var type = runner.schema.TypeIndex("Identities.Scout");
            var at = OffsetOf(type, "counts", out _);
            scout.Count(1000, 5000);
            yield return Until(() => lookout.counted == 5000, 10, "the match to count five thousand");
            var list = scout.counts;
            // The Scout's own values change every tick, so its fields are stored again and again: its list is taken
            // whole and found to hold the frame's elements, and isn't written. A walk through it started in one
            // frame goes on in the next, where a list written since says so
            using (var walk = list.GetEnumerator())
            {
                Assert.IsTrue(walk.MoveNext());
                var ticks = scout.ticks;
                var fills = PurrIdentities.Fills(typeof(Scout));
                yield return Until(() => scout.ticks >= ticks + 3, 10, "three ticks to pass");
                Assert.Greater(PurrIdentities.Fills(typeof(Scout)), fills, "the Scout's fields were stored meanwhile");
                Assert.DoesNotThrow(() => walk.MoveNext(), "the list wasn't written while it held the frame's elements");
                Assert.AreEqual(1001, walk.Current);
            }
            // What plain C# itself did to it is put right the next time the Scout's fields are stored
            list[7] = -1;
            list.RemoveAt(list.Count - 1);
            yield return Until(() => list.Count == 5000 && list[7] == 1007, 10, "the list to be the match's again");
            CollectionAssert.AreEqual(RawInts(post, "Identities.Scout", at), list);
            // ...and one the match changed is the match's the frame it does: a few more, then none
            scout.Count(1, 3);
            yield return Until(() => lookout.counted == 5003, 10, "the match to count three more");
            Assert.AreEqual(3, list[5002]);
            Assert.AreSame(list, scout.counts);
            CollectionAssert.AreEqual(RawInts(post, "Identities.Scout", at), list);
            scout.Forget();
            yield return Until(() => lookout.counted == 0, 10, "the match to empty the list");
            Assert.AreEqual(0, list.Count);
        }

        [UnityTest]
        public IEnumerator UnityIsAskedForTheJoysticksOnlyWhenTheyMayHaveChanged()
        {
            // The game started, and its first frames asked what there is: no frame asks again by itself
            for (var i = 0; i < 5; i++) yield return null;
            var asked = PurrInputReader.JoystickAsked;
            yield return Seconds(2.5f);
            Assert.AreEqual(asked, PurrInputReader.JoystickAsked, "two and a half seconds of frames asked Unity for the joysticks' names");
            // Told that the devices may have changed (the application has the focus again), the next frame asks
            // once, where the Input Manager is what the runner reads
            PurrInputReader.DevicesMayHaveChanged();
            yield return null;
            yield return null;
            var again = PurrInputReader.JoystickAsked - asked;
            Assert.LessOrEqual(again, 1);
            yield return Seconds(1.5f);
            Assert.AreEqual(asked + again, PurrInputReader.JoystickAsked);
            Debug.Log($"[measured] Unity asked for the joysticks' names, Unity {Application.unityVersion}: {asked} time(s) as the game started, {again} when told the devices may have changed, and in none of four seconds of frames otherwise");
        }
    }
}
