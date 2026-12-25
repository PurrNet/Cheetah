// What the package's post-processor wrote into the game's assemblies as Unity compiled them (Editor/CodeGen), proven
// in a match: the attributes Unity acts on, the simulation's fields read as plain fields with this frame's values, a
// [Command] method called as a method, and GetComponent of a class that comes and goes. This assembly is plain code
// of another assembly than the classes it reads, so what it reads here is said to the runtime as it loads, and the
// game's own plain code (Probe, Poisoned) is what the classes' own fills are for.

using System;
using System.Collections;
using System.Diagnostics;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using Entity = PurrNet.Cheetah.Entity;
using SimulatedIdentity = PurrNet.Cheetah.SimulatedIdentity;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.TestTools;
using Debug = UnityEngine.Debug;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public partial class MatchTests
    {
        // The value of `component` the frame's packet has for the entity `item` shows, read from the packet's own
        // bytes: what a field stored from it has to equal. Null where the entity hasn't the component.
        unsafe byte* Row(GameObject item, string component)
        {
            var type = runner.schema.TypeIndex(component);
            Assert.GreaterOrEqual(type, 0, $"the running game has {component}");
            runner.Read(component);
            var id = IdOf(item);
            var n = runner.packet.Rows((uint)type, out var stride, out var entities, out var values);
            for (var r = 0; r < n; r++)
            {
                if (runner.packet.Entity((int)entities[r]).id == id) return values + (long)r * stride;
            }
            return null;
        }

        // ...a whole number of it, int.MinValue while the packet in hand hasn't the component for the entity (the
        // first frame after it is asked for here)
        unsafe int IntOf(GameObject item, string component, string field)
        {
            var row = Row(item, component);
            if (row == null) return int.MinValue;
            return *(int*)(row + runner.schema.Type(runner.schema.TypeIndex(component)).Field(field).offset);
        }

        unsafe float FloatOf(GameObject item, string component, string field)
        {
            var row = Row(item, component);
            if (row == null) return float.NaN;
            return *(float*)(row + runner.schema.Type(runner.schema.TypeIndex(component)).Field(field).offset);
        }

        // Whether the frame's packet has `component` for the entity `item` shows
        unsafe bool HasRow(GameObject item, string component)
        {
            return Row(item, component) != null;
        }

        static Type[] Required(Type by)
        {
            return by.GetCustomAttributes(typeof(RequireComponent), false).Cast<RequireComponent>()
                .SelectMany(r => new[] { r.m_Type0, r.m_Type1, r.m_Type2 }).Where(t => t != null).ToArray();
        }

        [UnityTest]
        public IEnumerator ASimulatedClassRequiresWhatItNeedsAndIsOnAnObjectOnce()
        {
            // No source of the game's says either attribute: they were written into its assembly
            CollectionAssert.AreEquivalent(new[] { typeof(Mover) }, Required(typeof(Ball)), "a Ball's code takes a Mover");
            CollectionAssert.AreEquivalent(new[] { typeof(Health) }, Required(typeof(Poisoned)), "Poisoned's code takes a Health");
            CollectionAssert.IsEmpty(Required(typeof(Mover)));
            foreach (var type in new[] { typeof(Ball), typeof(Mover), typeof(Health), typeof(Launcher), typeof(Poisoned), typeof(Spinner) })
                Assert.IsTrue(type.IsDefined(typeof(DisallowMultipleComponent), false), $"{type.Name} is on an object once");
            // Not on the base class, where Unity would take it for every simulated class at once: two different ones
            // on an object would be refused
            Assert.IsFalse(typeof(SimulatedIdentity).IsDefined(typeof(DisallowMultipleComponent), false));
            Assert.IsFalse(typeof(Probe).IsDefined(typeof(DisallowMultipleComponent), false), "a plain script is left as written");

            // ...and Unity acts on them as on ones a source says
            var made = new GameObject("Made");
            Assert.IsNotNull(made.AddComponent<Ball>());
            Assert.IsTrue(made.GetComponent(typeof(Mover)) != null, "Unity added the Mover a Ball needs");
            Assert.IsNotNull(made.AddComponent<Health>(), "another simulated class goes beside them");
            LogAssert.ignoreFailingMessages = true; // Unity says a refusal in its own words, which differ by version
            var second = made.AddComponent<Ball>();
            LogAssert.ignoreFailingMessages = false;
            Assert.IsTrue(second == null, "a second Ball on one object is refused");
            Assert.AreEqual(1, made.GetComponents(typeof(Ball)).Length);
            Object.Destroy(made);
            yield return null;
        }

        [UnityTest]
        public IEnumerator PlainCodeReadsTheSimulationsFieldsWithThisFramesValues()
        {
            var health = patient.GetComponent<Health>();
            var probe = patient.GetComponent<Probe>();
            // The scene made it with 50, and it recovers a point a tick; poisoned, it falls one: every frame, the
            // field is what the frame's packet has, in this assembly's reading and in the game's own Update, which
            // ran before this did
            yield return Until(() => IntOf(patient, "Identities.Health", "value") >= 50, 10, "the packet to have the Patient's Health");
            health.Poison();
            yield return Until(() => health.HasComponent<Poisoned>(), 10, "the Patient to be poisoned");
            // ...over five ticks and more, counted as the match counts them (a packet's tick is how many have run)
            // and not in frames: a frame shows what the ticks since the frame before it made of the value, which is
            // none of them, one, or several where the machine was slow, and the value is a point lower for each.
            // Counted as five frames that changed with five points expected, a frame of two ticks failed this (one
            // PlayMode run in four on a loaded machine, 2026-12-05: "Expected: 46 But was: 45"). So one frame is made
            // slow here on purpose, and a frame of several ticks is among the ones looked at wherever this runs.
            var first = IntOf(patient, "Identities.Health", "value");
            var from = runner.packet.Tick;
            var last = first;
            var at = from;
            var frames = 0;
            var most = 0; // The most ticks one frame took
            var started = Time.realtimeSinceStartup;
            while (at - from < 5 || most < 2)
            {
                if (frames == 1) System.Threading.Thread.Sleep(120); // Three ticks and more of the game's sixty a second
                yield return null;
                frames++;
                var now = IntOf(patient, "Identities.Health", "value");
                var took = (int)(runner.packet.Tick - at);
                at = runner.packet.Tick;
                Assert.AreEqual(now, health.value, "the field is the frame's value");
                Assert.AreEqual(now, probe.health, "the game's own Update read the frame's value");
                Assert.AreEqual(last - took, now, $"a poisoned Health falls a point a tick, and this frame took {took}");
                most = Math.Max(most, took);
                last = now;
                if (Time.realtimeSinceStartup - started > 15) Assert.Fail($"Waited 15 seconds for five ticks to pass and one frame to take two: {at - from} passed over {frames} frames, the most in one frame {most}; the Patient's health is {now}");
            }
            Assert.AreEqual(first - (int)(at - from), last, $"the value fell a point for each of {at - from} ticks, over {frames} frames");
            Assert.Greater(first - last, 4);

            // A field no code of the game's own reads, and this assembly does: stored because this assembly said so
            var mover = launcher.GetComponent<Mover>();
            yield return Until(() => mover.travelled > 0.25f, 15, "the Launcher's Mover to have gone a quarter unit");
            for (var i = 0; i < 10; i++)
            {
                yield return null;
                Assert.AreEqual(FloatOf(launcher, "Identities.Mover", "travelled"), mover.travelled, "the field is the frame's value");
            }
            Assert.AreEqual(new Vector3(1, 0, 0), mover.velocity);

            // A field no plain code reads anywhere is never written: the match counts two shots, and the C# field is
            // what the scene's object was made with (read here without a line of code that loads it)
            var shooter = launcher.GetComponent<Launcher>();
            shooter.Fire(new Vector3(0, 0, 1));
            shooter.Fire(new Vector3(1, 0, 0));
            yield return Until(() => IntOf(launcher, "Identities.Launcher", "fired") == 2, 10, "the match to count both shots");
            yield return null;
            Assert.AreEqual(0, (int)typeof(Launcher).GetField("fired").GetValue(shooter), "a field nothing reads was written");
        }

        [UnityTest]
        public IEnumerator ASpawnedObjectWakesWithTheSimulationsValuesInItsFields()
        {
            var shooter = launcher.GetComponent<Launcher>();
            shooter.Fire(new Vector3(0, 0, 1));
            Ball ball = null;
            yield return Until(() => (ball = Object.FindAnyObjectByType<Ball>()) != null, 10, "a Ball to be made for the shot");
            var probe = ball.GetComponent<Probe>();
            // The prefab has no launcher and stands still: what Awake and OnEnable read is what the simulation
            // spawned the ball with, an entity reference and a vector
            Assert.AreNotEqual(default(Entity), shooter.entity);
            Assert.AreEqual(shooter.entity, probe.awakeLauncher, "Awake read the ball's launcher");
            Assert.AreEqual(shooter.entity, probe.enableLauncher, "OnEnable read the ball's launcher");
            Assert.Less(Vector3.Distance(probe.awakeVelocity, new Vector3(0, 0, 4)), 1e-3f, $"Awake read its Mover's velocity as {probe.awakeVelocity}");
            Assert.AreEqual(shooter.entity, ball.launcher);
            // Each Update since read an age that only grew, and is the frame's
            var made = ball.gameObject;
            float seen = 0;
            yield return Until(() =>
            {
                if (!made.activeInHierarchy) return true;
                seen = Mathf.Max(seen, probe.age);
                return false;
            }, 15, "the Ball to come home");
            Assert.Greater(seen, 0.3f, "its Update read its age as it flew");
            Assert.AreEqual(0, probe.ageWentBack, "no Update read an older age than the one before");
        }

        [UnityTest]
        public IEnumerator ACommandIsCalledAsAMethodAndMakesNothing()
        {
            Assert.IsNull(Object.FindAnyObjectByType<Ball>(), "no ball before a shot");
            var shooter = launcher.GetComponent<Launcher>();
            var health = patient.GetComponent<Health>();
            // The method's own code doesn't run here: the call is the command, which the match runs
            shooter.Fire(new Vector3(0, 0, 1));
            Assert.AreEqual(0, (int)typeof(Launcher).GetField("fired").GetValue(shooter));
            yield return Until(() => Object.FindAnyObjectByType<Ball>() != null, 10, "a Ball to be made for the shot");
            Assert.AreEqual(1, IntOf(launcher, "Identities.Launcher", "fired"));
            // One with no value, to the entity it is called on and to no other
            health.Poison();
            yield return Until(() => health.HasComponent<Poisoned>(), 10, "the Patient to be poisoned");
            Assert.IsFalse(tip.GetComponent<Health>().HasComponent<Poisoned>(), "the other Health wasn't poisoned");
            health.Cure();
            yield return Until(() => !health.HasComponent<Poisoned>(), 10, "the Patient to be cured");

            // Called again and again, a command makes nothing: its value is written where the game reads it
            if (!Allocations.Find()) Assert.Ignore($"Unity {Application.unityVersion} counts managed allocations in none of the ways known here: {Allocations.Tried}");
            var toward = new Vector3(0, 1, 0);
            Allocations.Begin();
            for (var i = 0; i < 8; i++)
            {
                shooter.Fire(toward);
                health.Cure();
            }
            var allocated = Allocations.End();
            var unit = Allocations.Unit;
            Allocations.Done();
            Assert.AreEqual(0, allocated, $"sixteen commands called as methods made {allocated} {unit}");
            yield return Until(() => IntOf(launcher, "Identities.Launcher", "fired") == 9, 10, "the match to count every shot");

            // On an object that shows no entity a command is nothing to send: said once, with the object
            var stray = new GameObject("Stray").AddComponent<Health>();
            LogAssert.Expect(LogType.Error, new Regex(@"^Purr: Health\.Poison was called on Stray, which has no entity in the match.*target\.entity != default"));
            stray.Poison();
            stray.Poison();
            Object.Destroy(stray.gameObject);
            yield return null;

            // ...and with no game running, the same: said once of a command, however often it is called
            Object.Destroy(runner.gameObject);
            yield return null;
            yield return null;
            LogAssert.Expect(LogType.Error, new Regex(@"^Purr: Health\.Cure was called with no game running"));
            health.Cure();
            health.Cure();
            yield return null;
        }

        [UnityTest]
        public IEnumerator AClassComesAndGoesWithItsEntitysComponent()
        {
            var health = patient.GetComponent<Health>();
            // No prefab or scene has a Poisoned: asked for, there is none, of the object or of a class on it
            Assert.IsTrue(patient.GetComponent<Poisoned>() == null);
            Assert.IsTrue(health.GetComponent<Poisoned>() == null);
            Assert.IsFalse(patient.TryGetComponent<Poisoned>(out _));
            Assert.AreEqual(0, patient.GetComponents(typeof(Poisoned)).Length);
            Assert.AreEqual(0, Seen.poisonedOn);

            // Its entity gains the component: the class is added to its object, knowing its entity and with the
            // frame's values beside it as it is switched on, and its own plain code runs from then
            health.Poison();
            yield return Until(() => patient.GetComponent<Poisoned>() != null, 10, "the Patient's object to get a Poisoned");
            var poisoned = patient.GetComponent<Poisoned>();
            Assert.AreSame(poisoned, health.GetComponent<Poisoned>(), "asked of a class beside it");
            Assert.IsTrue(health.TryGetComponent<Poisoned>(out var tried) && ReferenceEquals(tried, poisoned));
            Assert.IsTrue(poisoned.enabled);
            Assert.AreEqual(health.entity, poisoned.entity);
            Assert.AreEqual(1, Seen.poisonedOn);
            Assert.AreEqual(health.entity, Seen.poisonedEntity, "its OnEnable knew the entity");
            Assert.AreEqual(IntOf(patient, "Identities.Health", "value"), Seen.healthAsPoisoned, "its OnEnable read the Health beside it, with this frame's value");
            Assert.IsTrue(tip.GetComponent<Poisoned>() == null, "the other Health's object has none");
            var updates = Seen.poisonedUpdates;
            for (var i = 0; i < 5; i++) yield return null;
            Assert.AreEqual(updates + 5, Seen.poisonedUpdates, "its Update runs each frame while its entity is poisoned");

            // Its entity loses the component: the class stays on the object, switched off, and no question finds it
            health.Cure();
            yield return Until(() => patient.GetComponent<Poisoned>() == null, 10, "the Patient's Poisoned to be gone");
            Assert.AreEqual(1, Seen.poisonedOff, "its OnDisable ran");
            Assert.IsFalse(poisoned.enabled);
            Assert.IsTrue(health.GetComponent<Poisoned>() == null);
            Assert.IsFalse(patient.TryGetComponent<Poisoned>(out _));
            Assert.IsFalse(health.TryGetComponent<Poisoned>(out _));
            Assert.AreEqual(1, patient.GetComponents(typeof(Poisoned)).Length, "the class is still on the object");
            updates = Seen.poisonedUpdates;
            for (var i = 0; i < 5; i++) yield return null;
            Assert.AreEqual(updates, Seen.poisonedUpdates, "its Update doesn't run while its entity isn't poisoned");

            // ...and has it again: the same class, switched on
            health.Poison();
            yield return Until(() => patient.GetComponent<Poisoned>() != null, 10, "the Patient's Poisoned to be back");
            Assert.AreSame(poisoned, patient.GetComponent<Poisoned>());
            Assert.IsTrue(poisoned.enabled);
            Assert.AreEqual(2, Seen.poisonedOn);
            Assert.AreEqual(1, patient.GetComponents(typeof(Poisoned)).Length);

            // The game over, the object is as it was made: the class shows no entity, and is asked for as Unity asks
            Object.Destroy(runner.gameObject);
            yield return null;
            yield return null;
            Assert.AreEqual(default(Entity), poisoned.entity);
            Assert.AreSame(poisoned, patient.GetComponent<Poisoned>());
        }

        // What the frame's pass over the simulated classes costs, with balls in flight: each ball is a Ball and a
        // Mover whose fields are stored (its launcher and age, its velocity and how far it went), read by its Probe
        [UnityTest]
        public IEnumerator TheFramesPassOverTheClassesIsMeasured()
        {
            var shooter = launcher.GetComponent<Launcher>();
            // A tick takes sixteen commands of a player, and a ball flies some twenty ticks: sixteen shots a round,
            // the next once the match counted them
            for (var round = 1; round <= 6; round++)
            {
                for (var i = 0; i < 16; i++) shooter.Fire(new Vector3(i - 7.5f, round - 3.5f, 4));
                var shots = round * 16;
                yield return Until(() => IntOf(launcher, "Identities.Launcher", "fired") == shots, 10, $"the match to count {shots} shots");
            }
            yield return Until(() => SceneObjects.All<Ball>().Length >= 48, 10, "the balls to be in flight");
            PurrIdentities.TimedTicks = 0;
            PurrIdentities.TimedPasses = 0;
            PurrIdentities.Timed = true;
            var balls = 0;
            var instances = 0;
            var classes = 0;
            for (var i = 0; i < 100; i++)
            {
                yield return null;
                if (i != 0) continue;
                balls = SceneObjects.All<Ball>().Length;
                instances = PurrIdentities.Listed(out classes);
            }
            PurrIdentities.Timed = false;
            Assert.Greater(PurrIdentities.TimedPasses, 0);
            var average = PurrIdentities.TimedTicks * 1e6 / Stopwatch.Frequency / PurrIdentities.TimedPasses;
            Debug.Log($"[measured] the frame's pass over the simulated classes, Unity {Application.unityVersion}: {average:F1} microseconds a frame on average over {PurrIdentities.TimedPasses} frames, " +
                      $"with {balls} balls in flight at its start: {instances} instances of {classes} classes gone through");
            Assert.GreaterOrEqual(instances, 2 * balls, "each ball's two classes are gone through");

            // The same balls with the match paused: nothing any class shows changes from one frame to the next
            // (but the Scout's own view, which counts the seconds it is shown for)
            if (!runner.Pause()) yield break;
            for (var i = 0; i < 80; i++) yield return null;
            balls = SceneObjects.All<Ball>().Length;
            instances = PurrIdentities.Listed(out classes);
            PurrIdentities.TimedTicks = 0;
            PurrIdentities.TimedPasses = 0;
            PurrIdentities.Timed = true;
            for (var i = 0; i < 200; i++) yield return null;
            PurrIdentities.Timed = false;
            var still = PurrIdentities.TimedTicks * 1e6 / Stopwatch.Frequency / System.Math.Max(1, PurrIdentities.TimedPasses);
            Debug.Log($"[measured] the frame's pass over the simulated classes with the match paused and balls in flight, Unity {Application.unityVersion}: {still:F2} microseconds a frame on average over {PurrIdentities.TimedPasses} frames, " +
                      $"with {balls} balls in flight: {instances} instances of {classes} classes listed");
            Assert.IsTrue(runner.Resume(), "the match goes on");
            yield return Until(() => SceneObjects.All<Ball>().Length == 0, 20, "the balls to come home once the match goes on");
        }
    }
}
