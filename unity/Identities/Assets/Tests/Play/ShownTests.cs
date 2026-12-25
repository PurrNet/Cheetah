// Views and raises, played in Unity: the plan's Health on a placed object with
// Unity's own Animator, AudioSource and Image (Assets/Game/Shown/Health.cs), whose Views and C# event the lowering
// took out of the simulation, the package's generator wrote back as a part of the class, and the runner plays; its
// bar is a [View] of its own, plain C# every frame. A hit, a death whose
// effect is made where the simulation had the entity, frames in which nothing changed, an exception in a line, an
// object used again for another entity, and what ten thousand objects' lines cost a frame.
//
// Each test starts the scene and a runner of its own, as MatchTests does, and waits on the clock.

using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Debug = UnityEngine.Debug;
using Dial = Shown.Dial;
using Effects = Shown.Effects;
using Flood = Shown.Flood;
using Gauge = Shown.Gauge;
using IShownKept = PurrNet.Cheetah.IShownKept;
using IShownOnce = PurrNet.Cheetah.IShownOnce;
using Object = UnityEngine.Object;
using Spark = Shown.Spark;
using Struck = Shown.Health;

namespace Identities.Tests
{
    public class ShownTests
    {
        const string Arena = "Assets/Scenes/Arena.unity";
        const string Source = "Assets/Game/Shown/Health.cs";

        PurrRunner runner;
        GameObject target, bare, flood;
        Struck health;
        // What a HUD heard of the Target's C# event, and the exceptions the Console was told of
        readonly List<Vector2Int> told = new List<Vector2Int>(64);
        readonly List<string> thrown = new List<string>();

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            Dial.Sets = Dial.Rings = Dial.Woken = 0;
            Dial.Tallies.Clear();
            Dial.Fuses.Clear();
            told.Clear();
            thrown.Clear();
            yield return SceneManager.LoadSceneAsync(Arena, LoadSceneMode.Single);
            target = GameObject.Find("Target");
            bare = GameObject.Find("Bare");
            flood = GameObject.Find("Flood");
            Assert.IsNotNull(target, "the Arena scene has a Target (unity/tests/run.mjs --setup makes the scene)");
            Assert.IsNotNull(bare);
            Assert.IsNotNull(flood);
            health = target.GetComponent<Struck>();
            // A HUD subscribes as the scene loads, before the match has the object
            health.OnHealthChanged += (now, most) => told.Add(new Vector2Int(now, most));
            // What the lines play is silence, to ears that hear nothing
            new GameObject("Ears").AddComponent<AudioListener>();
            AudioListener.volume = 0;
            var silence = AudioClip.Create("Silence", 44100, 1, 44100, false);
            health.hitSound.clip = silence;
            bare.GetComponent<Struck>().hitSound.clip = silence;
            Application.logMessageReceived += Logged;
            PurrIdentities.RunnerForOpenScenes();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Showing(target) && Showing(bare) && Showing(flood), 30, "the match to show the Target, the Bare one and the Flood");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            Application.logMessageReceived -= Logged;
            PurrShown.Timed = false;
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        void Logged(string condition, string stack, LogType type)
        {
            if (type == LogType.Exception) thrown.Add(condition + "\n" + stack);
        }

        static bool Showing(GameObject item)
        {
            return item.TryGetComponent<PurrEntity>(out var view) && view.showing;
        }

        // The Flood's script, as Unity has it on the object. Not `GetComponent<Flood>()`: that asks for a simulated
        // class, which the package answers for the entity, and to answer it the frame goes through the class. No
        // code here asks, so that what the frame goes through a class for is its shown lines' alone.
        Flood Flooding => (Flood)flood.GetComponent(typeof(Flood));

        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        static IEnumerator Seconds(float seconds)
        {
            var started = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - started < seconds) yield return null;
        }

        // The line of the game's file that holds `text`, as an editor counts lines
        static int LineOf(string text)
        {
            var lines = File.ReadAllLines(Source);
            for (var i = 0; i < lines.Length; i++)
            {
                if (lines[i].Contains(text)) return i + 1;
            }
            Assert.Fail($"{Source} has no line with `{text}`");
            return 0;
        }

        string Thrown => thrown.Count == 0 ? "" : "the Console was told of:\n" + string.Join("\n", thrown);

        // Every simulated object is destroyed with its scene while the match runs on and still has their entities, which
        // other objects are then made for: no [View] is called on the ones that are gone.
        [UnityTest]
        public IEnumerator NoViewRunsOnObjectsThatWentWithTheirScene()
        {
            var menu = SceneManager.CreateScene("Menu");
            SceneManager.SetActiveScene(menu);
            SceneManager.MoveGameObjectToScene(runner.gameObject, menu);
            yield return SceneManager.UnloadSceneAsync(Arena);
            Assert.IsTrue(health == null, "the Target went with its scene");
            yield return Seconds(1);
            Assert.AreEqual("", Thrown);
            Assert.IsTrue(runner != null && runner.running, "the runner runs on");
        }

        // The class compiled with the part the generator wrote of it: Unity loaded the generator from the package's
        // analyzer DLL. And the first frame an object shows its entity, its C# event, kept true, is raised once with
        // what the match has, and its [View] shows it: the bar is the entity's health and not the Image's own, the HUD
        // is told, and no View is played for anything that went before.
        [UnityTest]
        public IEnumerator TheFirstFrameShowsWhatTheMatchHasAndPlaysNothing()
        {
            Assert.IsTrue(typeof(IShownOnce).IsAssignableFrom(typeof(Struck)), "Health has the part with its lines shown once");
            Assert.IsTrue(typeof(IShownKept).IsAssignableFrom(typeof(Struck)), "...and with its lines kept true");
            yield return Until(() => told.Count > 0, 10, "the Target's first frame to tell its health");
            Assert.AreEqual(new Vector2Int(80, 100), told[0], "the HUD is told what the match has");
            Assert.AreEqual(0.8f, health.healthBar.fillAmount, "the bar is the entity's health, not the Image's own 1");
            Assert.AreEqual(80, health.health);
            Assert.IsFalse(health.animator.GetBool("Hit"), "no hit was shown");
            Assert.IsFalse(health.hitSound.isPlaying);
            // Frames and ticks pass with nothing changed: nothing is shown again
            yield return Seconds(0.5f);
            Assert.AreEqual(1, told.Count, "its event was raised once, with nothing changed since");
            Assert.AreEqual(0, PurrShown.Played, "no line shown once was played");
            Assert.AreEqual(0, PurrShown.Dropped);
            Assert.IsEmpty(thrown, Thrown);
        }

        [UnityTest]
        public IEnumerator AHitIsShownOnceAndTheBarIsKeptTrue()
        {
            yield return Until(() => told.Count > 0, 10, "the Target's first frame");
            // Whether this Unity plays sound here at all (a machine with no device doesn't): asked of a source of its own
            var probe = new GameObject("Probe").AddComponent<AudioSource>();
            probe.clip = health.hitSound.clip;
            probe.Play();
            var sounds = probe.isPlaying;
            Object.Destroy(probe.gameObject);

            health.Strike(25);
            yield return Until(() => told.Count > 1 && PurrShown.Played > 0, 10, "the hit to be shown");
            Assert.AreEqual(new Vector2Int(55, 100), told[1], "the HUD is told the health the hit left");
            Assert.AreEqual(55 / 100f, health.healthBar.fillAmount, "healthBar.fillAmount = health / (float)maxHealth, against Unity's Image");
            Assert.AreEqual(55, health.health);
            Assert.AreEqual(1, PurrShown.Played, "the View's two lines are one event, played once");
            Assert.IsTrue(health.animator.GetBool("Hit"), "animator.SetTrigger(\"Hit\") ran against Unity's Animator");
            if (sounds) Assert.IsTrue(health.hitSound.isPlaying, "hitSound.Play() ran against Unity's AudioSource");
            Debug.Log($"[measured] hitSound.Play() in a shown line, Unity {Application.unityVersion}: {(sounds ? "the AudioSource plays" : "this Unity plays no sound here, so the AudioSource wasn't asked")}");

            // Frames and ticks pass: the hit is not shown again
            health.animator.ResetTrigger("Hit");
            yield return Seconds(0.5f);
            Assert.AreEqual(2, told.Count);
            Assert.AreEqual(1, PurrShown.Played);
            Assert.IsFalse(health.animator.GetBool("Hit"));

            // Another hit is another show
            health.Strike(5);
            yield return Until(() => told.Count > 2 && PurrShown.Played > 1, 10, "the second hit to be shown");
            Assert.AreEqual(new Vector2Int(50, 100), told[2]);
            Assert.AreEqual(0.5f, health.healthBar.fillAmount);
            Assert.AreEqual(2, PurrShown.Played);
            Assert.IsTrue(health.animator.GetBool("Hit"));
            Assert.AreEqual(0, PurrShown.Dropped);
            Assert.IsEmpty(thrown, Thrown);
        }

        // A frame's pass over the classes leaves one alone whose values in the packet are the last frame's
        // (PurrIdentities.Unchanged). Its lines kept true are then not looked for: nothing was stored, so no
        // instance's fields are compared with their copies. The frame that shows a change stores it and looks, and
        // the line runs once, for the instance that changed.
        [UnityTest]
        public IEnumerator ALineKeptTrueIsLookedForOnlyInAFrameThatStoredItsClass()
        {
            yield return Until(() => told.Count > 0, 10, "the Target's first frame");
            Assert.GreaterOrEqual(PurrShown.Scans(typeof(Struck)), 1, "Health has lines kept true, looked for in the frame that first stored its fields");
            Assert.AreEqual(-1, PurrShown.Scans(typeof(Flood)), "a class with no line kept true is never looked at for one");
            var fills = 0;
            var still = 0;
            bool Rests()
            {
                var now = PurrIdentities.Fills(typeof(Struck));
                still = now == fills ? still + 1 : 0;
                fills = now;
                return still >= 5;
            }
            yield return Until(Rests, 10, "five frames in a row that stored nothing of Health");
            var scans = PurrShown.Scans(typeof(Struck));
            var frames = Time.frameCount;
            yield return Seconds(0.5f);
            frames = Time.frameCount - frames;
            Assert.Greater(frames, 5);
            Assert.AreEqual(fills, PurrIdentities.Fills(typeof(Struck)), $"nothing of Health changed, so none of {frames} frames stored it");
            Assert.AreEqual(scans, PurrShown.Scans(typeof(Struck)), $"...and none of those {frames} frames compared its instances' fields with their copies");
            Assert.AreEqual(1, told.Count);

            // A hit on one of the two: the frame that shows it stores the class and looks, and that one's line runs
            var bars = bare.GetComponent<Struck>().healthBar.fillAmount;
            health.Strike(25);
            yield return Until(() => told.Count > 1, 10, "the hit's health to be shown");
            Assert.AreEqual(new Vector2Int(55, 100), told[1]);
            Assert.AreEqual(55 / 100f, health.healthBar.fillAmount);
            Assert.Greater(PurrIdentities.Fills(typeof(Struck)), fills, "the frame that showed the hit stored the class");
            Assert.Greater(PurrShown.Scans(typeof(Struck)), scans, "...and compared its instances' fields");
            Assert.AreEqual(bars, bare.GetComponent<Struck>().healthBar.fillAmount, "the Bare one, which nothing hit, shows its own health still");
            // ...and with the hit shown, frames pass that look at nothing again
            still = 0;
            yield return Until(Rests, 10, "five frames in a row that stored nothing of Health, after the hit");
            var looked = PurrShown.Scans(typeof(Struck)) - scans;
            scans = PurrShown.Scans(typeof(Struck));
            frames = Time.frameCount;
            yield return Seconds(0.5f);
            frames = Time.frameCount - frames;
            Assert.AreEqual(scans, PurrShown.Scans(typeof(Struck)), $"none of {frames} frames after the hit compared a field");
            Assert.AreEqual(2, told.Count, "the hit's line kept true ran once");
            Assert.AreEqual(0, PurrShown.Dropped);
            Assert.IsEmpty(thrown, Thrown);
            Debug.Log($"[measured] a line kept true at rest, Unity {Application.unityVersion}: Health's two instances were compared in {looked} frames for one hit, and in none of {frames} frames with nothing changed");
        }

        // The hit that kills destroys the entity in the tick that shows it: by the frame that hears the lines, the
        // match has no such entity. They are played on its object before the runner lets it go, and the effect, Unity's
        // Instantiate of a prefab with no simulated class, is made once, where the simulation had the entity, which the
        // line was handed: no entity of the match's, its object there as the death's line runs.
        [UnityTest]
        public IEnumerator ADeathsEffectIsMadeWhereTheSimulationHadTheEntity()
        {
            yield return Until(() => told.Count > 0, 10, "the Target's first frame");
            var from = target.transform.position;
            yield return Until(() => target.transform.position.z > from.z + 0.5f, 15, "the Target's Mover to move it half a unit");
            var last = target.transform.position;
            health.Strike(1000);
            yield return Until(() =>
            {
                if (target.activeInHierarchy) last = target.transform.position;
                return Effects.Made().Count > 0;
            }, 10, "the death's effect to be made");
            var made = Effects.Made();
            Assert.AreEqual(1, made.Count, "the effect made once");
            Assert.IsNull(made[0].GetComponent<PurrEntity>(), "Unity's object alone, no entity's");
            var at = made[0].transform.position;
            Assert.AreEqual(from.x, at.x, 1e-5f);
            Assert.AreEqual(from.y, at.y, 1e-5f);
            Assert.Greater(at.z, from.z + 0.4f, "not where the scene put the object");
            Assert.AreEqual(last.z, at.z, 0.25f, $"where the simulation had the entity as it died: its object was last at {last.z}, a frame's blend behind");
            yield return Until(() => !target.activeInHierarchy, 10, "the Target's object to be let go");
            Assert.AreEqual(2, PurrShown.Played, "the hit's lines and the death's, each once");
            Assert.AreEqual(0, PurrShown.Dropped, "no line was lost for an entity that was gone by its frame");
            // Nothing more comes of it
            yield return Seconds(0.3f);
            Assert.AreEqual(1, Effects.Made().Count);
            Assert.AreEqual(2, PurrShown.Played);
            Assert.IsEmpty(thrown, Thrown);
        }

        // A line that throws (an Animator nobody assigned) is said in the Console at the game's own file and line,
        // where the developer wrote it, and takes nothing else with it: the raise and the [View] run, the match goes
        // on, and the next object's Views are shown.
        [UnityTest]
        public IEnumerator AnExceptionInAShownLineIsSaidAtTheGamesOwnLine()
        {
            yield return Until(() => told.Count > 0, 10, "the Target's first frame");
            var unset = bare.GetComponent<Struck>();
            Assert.IsTrue(unset.animator == null, "the Bare one's Animator was never assigned");
            var line = LineOf("animator.SetTrigger(\"Hit\");");
            // (The editor says which variable was never assigned; a player says NullReferenceException)
            LogAssert.Expect(LogType.Exception, new Regex("UnassignedReferenceException|NullReferenceException"));
            unset.Strike(5);
            yield return Until(() => thrown.Count > 0, 10, "the line's exception to reach the Console");
            Debug.Log($"[measured] an exception in a shown line, Unity {Application.unityVersion}: {thrown[0].Replace("\r", "").Replace("\n", " | ")}");
            // (Mono and IL2CPP write a frame's place as `(at Assets/Game/Shown/Health.cs:38)`, Unity 7000's CoreCLR
            // as `in Assets/Game/Shown/Health.cs:line 38`)
            Assert.IsTrue(Regex.IsMatch(thrown[0], $@"Health\.cs:(line )?{line}\b"), $"the exception is said at {Source}, line {line}, where `animator.SetTrigger(\"Hit\")` is written:\n{thrown[0]}");
            // ...and that line is the first of the project's files its stack names, which is where the Console's
            // entry opens (the frames above it are Unity's own, which name no file)
            var first = Regex.Match(thrown[0], @"(?:\(at |\bin )(?:\./)?(Assets/[^):\r\n]*):(?:line )?(\d+)");
            Assert.IsTrue(first.Success, "the stack names a file of the project");
            Assert.AreEqual($"{Source}:{line}", first.Groups[1].Value + ":" + first.Groups[2].Value);
            yield return Until(() => unset.health == 95 && unset.healthBar.fillAmount == 0.95f, 10, "the Bare one's [View] to show the hit");
            Assert.IsFalse(unset.hitSound.isPlaying, "the line after the one that threw didn't run, as in Unity");
            Assert.AreEqual(1, thrown.Count, "said once");

            // The object beside it is shown as ever
            health.Strike(5);
            yield return Until(() => told.Count > 1 && health.animator.GetBool("Hit"), 10, "the Target's hit to be shown after the Bare one's threw");
            Assert.AreEqual(new Vector2Int(75, 100), told[1]);
            Assert.AreEqual(1, thrown.Count);
        }

        // A spawn's effect in `Awake` (Assets/Game/Shown/Spark.cs: `pop.Play(); dial.Woke(power);`). The simulation
        // runs a marked Awake as the spawn is applied at the end of its tick, so its lines shown once are sent in the
        // tick that makes the entity: the frame that shows that tick makes the entity's GameObject and plays them on
        // it, once, in that same frame. Unity itself calls no Awake of the class on the object it instantiates.
        [UnityTest]
        public IEnumerator ASpawnsAwakeLinesArePlayedOnceOnTheObjectMadeForIt()
        {
            yield return Until(() => told.Count > 0, 10, "the Target's first frame");
            Assert.AreEqual(0, SceneObjects.All<Spark>(inactive: true).Length, "no spark yet");
            var woken = Dial.Woken;
            var played = PurrShown.Played;
            Flooding.Kindle(5);
            Spark[] sparks = null;
            var frames = 0;
            yield return Until(() =>
            {
                frames++;
                sparks = SceneObjects.All<Spark>();
                return sparks.Length == 1;
            }, 10, "the spark's object to be made");
            // The frame that made the object is the frame that played its Awake's lines: no frame shows the spark
            // without them, and none plays them before there is an object to play them on
            var made = Time.frameCount;
            var first = sparks[0];
            var dial = first.dial;
            Assert.IsNotNull(dial, "the prefab's own Dial, which the instance's field names");
            Assert.AreEqual(1, dial.woke, $"Awake's lines were played in the frame the spark's object was made (frame {made}, {frames} frames after the command)");
            Assert.AreEqual(made, dial.wokeFrame, "...that frame, and no later one");
            Assert.AreEqual(6, dial.wokeWith, "`dial.Woke(power)` was handed the power as Awake left it: 5 and one");
            Assert.AreEqual(1, PurrShown.Played - played, "the View's two lines are one event, played once");
            Assert.AreEqual(1, Dial.Woken - woken);
            Assert.AreEqual(0, PurrShown.Dropped, "no line was dropped for want of an object");

            // Frames and ticks pass: Awake ran once, in the simulation; Unity woke the object it instantiated and
            // called nothing of the class, or plain C# would have told the Dial again with the prefab's own 0 and one
            yield return Seconds(0.3f);
            Assert.AreEqual(1, dial.woke);
            Assert.AreEqual(6, first.power, "the simulation ran Awake once");

            // Another spark is another object, and each has heard its own Awake alone
            Flooding.Kindle(8);
            yield return Until(() => (sparks = SceneObjects.All<Spark>()).Length == 2, 10, "the second spark's object to be made");
            var second = sparks[0] == first ? sparks[1] : sparks[0];
            Assert.AreEqual(1, second.dial.woke, "the second spark's lines were played in the frame its object was made");
            Assert.AreEqual(Time.frameCount, second.dial.wokeFrame);
            Assert.AreEqual(9, second.dial.wokeWith);
            Assert.AreEqual(1, dial.woke, "the first spark heard nothing of the second's");
            Assert.AreEqual(6, dial.wokeWith);
            Assert.AreEqual(2, PurrShown.Played - played);
            Assert.AreEqual(0, PurrShown.Dropped);
            Assert.IsEmpty(thrown, Thrown);
        }

        // A line shown once in code no event starts (Assets/Game/Shown/Flood.cs, `Pulse`): each pulse tells plain C#
        // once, with which pulse it is and the count the simulation had as the line ran; a command that changes
        // the count changes what the pulses after it are handed; and with the pulses stopped nothing is told. Two
        // editors play the same lines as a client predicts them (unity/tests/transports, ShownLinesTests.cs).
        [UnityTest]
        public IEnumerator APulsesLineIsPlayedOnceEachTimeWithWhatTheSimulationHad()
        {
            yield return Until(() => told.Count > 0, 10, "the Target's first frame");
            var played = PurrShown.Played;
            Flooding.Pace(5);
            yield return Until(() => Dial.Tallies.Count >= 3, 10, "three pulses to be shown");
            Flooding.Tally(7);
            yield return Until(() => Dial.Tallies[Dial.Tallies.Count - 1].made == 7, 10, "a pulse to be handed the count the command left");
            Flooding.Pace(0);
            yield return Seconds(0.5f);
            var count = Dial.Tallies.Count;
            yield return Seconds(0.5f);
            Assert.AreEqual(count, Dial.Tallies.Count, "no pulse, no line");
            for (var i = 0; i < count; i++)
            {
                var one = Dial.Tallies[i];
                Assert.AreEqual(i + 1, one.pulse, "each pulse is told once, in order");
                Assert.IsTrue(one.made == 0 || one.made == 7, $"pulse {one.pulse} was handed {one.made}");
                if (i > 0) Assert.GreaterOrEqual(one.made, Dial.Tallies[i - 1].made, "0 until the command, 7 from it on");
            }
            Assert.AreEqual(count, PurrShown.Played - played, "a pulse's line is one run, played once");
            Assert.AreEqual(0, PurrShown.Dropped);
            Assert.IsEmpty(thrown, Thrown);
        }

        // A line shown once in a coroutine (Assets/Game/Shown/Health.cs, `Burn`), Unity's own way to wait and where
        // Unity code most often has a sound or an effect: one line as the fuse is lit and one when its wait ends.
        // The wait is the match's time, so the second is played in the frame that first shows the tick the wait
        // ends in, so many ticks after the first, once, handed the coroutine's own local and what the simulation
        // has by then (the health a hit left while it waited, and how many fuses have burnt). A fuse lit while
        // the first burns is a coroutine of its own, with its own wait; and one whose object dies while it burns
        // plays nothing more, as Unity stops a destroyed object's coroutines.
        [UnityTest]
        public IEnumerator ACoroutinesLineAfterItsWaitIsPlayedWhenTheWaitEnds()
        {
            const int Rate = 60; // The game's ticks a second (a runner's Tick Rate)
            yield return Until(() => told.Count > 0, 10, "the Target's first frame");
            var played = PurrShown.Played;
            // For each thing a fuse told: the tick the frame before the one that told it had shown, and the tick
            // its own frame showed. The runner shows its frame before anything here runs (its execution order),
            // so what was told since this was last asked was told in this frame.
            var before = new List<uint>();
            var with = new List<uint>();
            var last = runner.packet.Tick;
            bool Told(int count)
            {
                var now = runner.packet.Tick;
                while (with.Count < Dial.Fuses.Count)
                {
                    before.Add(last);
                    with.Add(now);
                }
                last = now;
                return Dial.Fuses.Count >= count;
            }
            // The tick a line ran in, as a packet counts them. `Time.time` is the match's clock as a tick starts
            // (0 in the first one), and a packet's tick is how many have run: a line handed the time t ran in
            // tick t * Rate + 1.
            int Tick(int at) => Mathf.RoundToInt(Dial.Fuses[at].time * Rate) + 1;
            string All()
            {
                var each = new List<string>();
                for (var i = 0; i < Dial.Fuses.Count; i++)
                {
                    var one = Dial.Fuses[i];
                    each.Add($"fuse {one.fuse} {(one.burnt == 0 ? "lit" : $"burnt, {one.burnt} by then")}, health {one.health}, in tick {Tick(i)} (Unity's frame {one.frame}, which showed tick {with[i]} after {before[i]})");
                }
                return string.Join("; ", each);
            }
            int Of(int fuse, bool burnt)
            {
                var found = -1;
                for (var i = 0; i < Dial.Fuses.Count; i++)
                {
                    if (Dial.Fuses[i].fuse != fuse || Dial.Fuses[i].burnt != 0 != burnt) continue;
                    Assert.AreEqual(-1, found, $"fuse {fuse} tells once {(burnt ? "when it has burnt" : "as it is lit")}: {All()}");
                    found = i;
                }
                Assert.AreNotEqual(-1, found, $"fuse {fuse} tells {(burnt ? "when it has burnt" : "as it is lit")}: {All()}");
                return found;
            }

            health.Light(2f);
            yield return Until(() => Told(1), 10, "the first fuse's line as it is lit");
            health.Strike(25);
            health.Light(0.5f);
            yield return Until(() => Told(4), 10, "both fuses' lines as their waits end");
            var until = Time.realtimeSinceStartup + 0.5f;
            yield return Until(() => Told(0) && Time.realtimeSinceStartup >= until, 10, "half a second more");
            Assert.AreEqual(4, Dial.Fuses.Count, $"each fuse tells once as it is lit and once when it has burnt: {All()}");
            int lit1 = Of(1, false), lit2 = Of(2, false), burnt1 = Of(1, true), burnt2 = Of(2, true);

            // The wait is the match's: so many ticks, whatever Unity's frames did meanwhile
            Assert.AreEqual(2 * Rate, Tick(burnt1) - Tick(lit1), $"two seconds' wait is {2 * Rate} ticks: {All()}");
            Assert.AreEqual(Rate / 2, Tick(burnt2) - Tick(lit2), $"half a second's is {Rate / 2}: {All()}");
            // Each line is played in the frame that first shows its tick: the line after the wait not before the
            // match this machine shows has the wait ended, and not a frame after
            for (var i = 0; i < 4; i++)
            {
                Assert.Less(before[i], (uint)Tick(i), $"a line is played in the frame that first shows its tick, not a frame after: {All()}");
                Assert.GreaterOrEqual(with[i], (uint)Tick(i), $"a line is played when its tick is shown, not before: {All()}");
            }
            // What the lines were handed: the coroutine's own local, kept across its wait, and what the simulation
            // had as each line ran. The second fuse was lit while the first burnt, and its wait ended first
            Assert.AreEqual(80, Dial.Fuses[lit1].health, "the first fuse was lit before the hit");
            Assert.IsTrue(Dial.Fuses[lit2].health == 80 || Dial.Fuses[lit2].health == 55, $"the second fuse was lit in the tick of the hit's command, before its event was handled or after: {All()}");
            Assert.Less(Tick(lit2), Tick(burnt1), $"the second fuse was lit while the first burnt: {All()}");
            Assert.Less(Tick(burnt2), Tick(burnt1), $"a fuse lit while another burns is a coroutine of its own, and its shorter wait ends first: {All()}");
            Assert.AreEqual(1, Dial.Fuses[burnt2].burnt, $"the line after a wait is handed what the simulation has when the wait ends: {All()}");
            Assert.AreEqual(55, Dial.Fuses[burnt2].health, $"...the health the hit left while the coroutine waited: {All()}");
            Assert.AreEqual(2, Dial.Fuses[burnt1].burnt, $"two fuses have burnt when the first one's wait ends: {All()}");
            Assert.AreEqual(55, Dial.Fuses[burnt1].health);
            Assert.AreEqual(5, PurrShown.Played - played, "each of a coroutine's Views is played once, and the hit's View of two lines once");
            var measured = All();

            // A fuse whose object dies while it burns: the coroutine ends with its entity, and the line after its
            // wait is never played
            health.Light(1f);
            yield return Until(() => Told(5), 10, "the third fuse's line as it is lit");
            var effects = Effects.Made().Count;
            health.Strike(1000);
            yield return Until(() => Told(0) && Effects.Made().Count > effects, 10, "the death's effect to be made");
            until = Time.realtimeSinceStartup + 1.5f;
            yield return Until(() => Told(0) && Time.realtimeSinceStartup >= until, 10, "a second and a half more, past the third fuse's wait");
            Assert.AreEqual(5, Dial.Fuses.Count, $"a fuse whose object died while it burnt tells nothing when its wait would have ended: {All()}");
            Assert.AreEqual(3, Dial.Fuses[4].fuse);
            Assert.AreEqual(0, Dial.Fuses[4].burnt);
            Assert.AreEqual(8, PurrShown.Played - played, "the third fuse's first line, the deadly hit's two and the death's effect, and nothing after");
            Assert.AreEqual(0, PurrShown.Dropped);
            Assert.IsEmpty(thrown, Thrown);
            Debug.Log($"[measured] a coroutine's shown lines, Unity {Application.unityVersion}: {measured}; a third fuse, lit and its object dead before its wait ended, told once");
        }

        // A GameObject the runner lets go is kept for the next entity of its prefab (the pool). What it shows of the
        // next one starts from the first: every line kept true runs for it, whatever the object last showed.
        [UnityTest]
        public IEnumerator AnObjectUsedAgainShowsItsNextEntityFromTheFirst()
        {
            var pours = Flooding;
            pours.Pour(3, 5);
            yield return Until(() => Dial.Rings == 3, 20, "three gauges to fill to 5 and ring");
            var first = SceneObjects.All<Dial>(inactive: true);
            Assert.AreEqual(3, first.Length);
            foreach (var dial in first)
            {
                Assert.AreEqual(5, dial.limit, "its line kept true ran with the limit it was made with");
                Assert.AreEqual(5, dial.rang, "its View was handed the level it rang at");
                Assert.AreEqual(1, dial.rings);
            }
            pours.Drain();
            yield return Until(() => SceneObjects.All<Dial>().Length == 0, 20, "the gauges' objects to be let go");
            var setsThen = new Dictionary<Dial, int>();
            foreach (var dial in first) setsThen[dial] = dial.sets;
            pours.Pour(3, 7);
            yield return Until(() => Dial.Rings == 6, 20, "three more gauges to fill to 7 and ring");
            var second = SceneObjects.All<Dial>(inactive: true);
            Assert.AreEqual(3, second.Length, "the three objects were used again");
            foreach (var dial in second)
            {
                Assert.IsTrue(setsThen.ContainsKey(dial));
                Assert.AreEqual(7, dial.limit, "the next entity's limit is shown, though nothing of the object's fields said it had changed since the first");
                Assert.AreEqual(7, dial.rang);
                Assert.AreEqual(2, dial.rings);
                Assert.Greater(dial.sets, setsThen[dial]);
            }
            Assert.AreEqual(0, PurrShown.Dropped);
            Assert.IsEmpty(thrown, Thrown);
        }

        // What a frame's shown lines cost with ten thousand objects of one class, each with a C# event raised from two
        // fields (a float and a whole number), kept true, and a View: while every gauge fills, each frame moves each
        // one's float (a float is the frame's blend of two ticks), so every instance's line runs; the tick they fill
        // in sends ten thousand lines shown once, heard in one frame; and after it nothing changes. Nothing is made
        // in any of them.
        [UnityTest]
        [Timeout(600000)]
        public IEnumerator TenThousandObjectsLinesAreMeasuredAndMakeNothing()
        {
            const int Count = 10000;
            const int Limit = 900; // Thirty seconds of filling
            var counts = Allocations.Find();
            var unit = Allocations.Unit;
            var splashes = Dial.Splashes;
            // An entity let go before anything is counted, as the frame's own test flies balls first: the first one a
            // match lets go of has Mono compile the runner's way of letting go (Unity's JIT, in the editor), which
            // fell in the first counted frame now and then, two allocations
            var launcher = GameObject.Find("Launcher");
            Assert.IsNotNull(launcher, "the Arena scene has a Launcher");
            Assert.IsTrue(runner.SendCommand("Identities.Launcher_Fire", launcher.GetComponent<PurrEntity>().entity.id, new object[] { new Vector3(0, 0, 1) }));
            yield return Until(() => SceneObjects.All<Identities.Ball>().Length == 1, 10, "a ball in flight");
            yield return Until(() => SceneObjects.All<Identities.Ball>().Length == 0, 15, "the ball to come home and be let go");
            Flooding.Pour(Count, Limit);
            yield return Until(() => Dial.Sets >= Count, 240, $"{Count} gauges to be made and shown for the first time");
            // The Flood's own View, handed what it reads. Its class has no line kept true and no plain code of its
            // own, so no frame goes through it (nothing lists its instance): the View is played for the event the
            // game sent all the same
            Assert.AreEqual(1, Dial.Splashes - splashes, "the Flood's line was played once");
            Assert.AreEqual(Count, Dial.Splashed, "...handed the count the command was sent");
            var listed = typeof(PurrNet.Cheetah.SimulatedIdentity).GetField("listed", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic);
            Assert.NotNull(listed, "the field that says which class's list an object is in");
            Assert.IsNull(listed.GetValue(Flooding), "a class whose lines are shown once and handed their values is not gone through each frame");
            Assert.NotNull(listed.GetValue(Object.FindAnyObjectByType<Gauge>()), "...and one with a line kept true is");
            var start = new GameObject("Frame start").AddComponent<FrameStart>();
            var end = new GameObject("Frame end").AddComponent<FrameEnd>();
            // A rest is waited out before anything is counted, as the frame's own test does (MatchTests,
            // ARunnersFrameAllocatesNothing): what the frame's pass keeps of a class's rows grows with them in the
            // frame the class is next compared, and one whose rows change every frame, as the gauges' do, is left
            // uncompared `Resting` frames at a time. So the copy made for ten thousand rows can come up to that many
            // frames after the gauges did, which on a machine that runs few frames a tick was inside the forty
            // counted below (one allocation, twice in two launches on a loaded machine): an entity made, late, and
            // not a frame's ordinary work.
            for (var i = 0; i < PurrIdentities.Resting + PurrIdentities.Restless + 5; i++) yield return null;

            // Filling: every instance's line runs every frame
            Frame.Reset();
            PurrShown.TimedTicks = PurrShown.TimedWorst = 0;
            PurrShown.TimedPasses = 0;
            PurrShown.Timed = true;
            // ...and the frame's fill of the fields the lines follow (the pass over the classes), timed beside it
            PurrIdentities.TimedTicks = 0;
            PurrIdentities.TimedPasses = 0;
            PurrIdentities.Timed = true;
            var sets = Dial.Sets;
            AllocationsFound.Begin();
            for (var i = 0; i < 40; i++) yield return null;
            PurrShown.Timed = false;
            PurrIdentities.Timed = false;
            var changedFill = PurrIdentities.TimedTicks * 1e6 / Stopwatch.Frequency / Math.Max(1, PurrIdentities.TimedPasses);
            var changedFrames = PurrShown.TimedPasses;
            var changed = PurrShown.TimedTicks * 1e6 / Stopwatch.Frequency / Math.Max(1, changedFrames);
            var ran = (Dial.Sets - sets) / (double)Math.Max(1, changedFrames);
            var changedMade = Frame.Allocated;
            var changedApart = Frame.Apart;
            var changedWhole = Frame.Ticks * 1e6 / Stopwatch.Frequency / Math.Max(1, Frame.Frames);
            Assert.AreEqual(0, Dial.Rings, "the gauges were still filling while their frames were measured");
            Assert.Greater(ran, Count * 0.9, $"each frame ran nearly every gauge's line kept true ({ran:F0} of {Count} a frame)");
            yield return AllocationsFound.Settle();
            var changedFound = AllocationsFound.End();

            // The tick they fill in: ten thousand lines shown once, in one frame
            var played = PurrShown.Played;
            PurrShown.TimedTicks = PurrShown.TimedWorst = PurrShown.TimedOnce = 0;
            PurrShown.TimedPasses = 0;
            PurrShown.Timed = true;
            Frame.Reset();
            yield return Until(() => Dial.Rings >= Count, 120, "every gauge to fill and ring");
            for (var i = 0; i < 3; i++) yield return null;
            PurrShown.Timed = false;
            var rung = PurrShown.TimedOnce * 1e6 / Stopwatch.Frequency;
            var rungMade = Frame.Allocated;
            var rungApart = Frame.Apart;
            Assert.AreEqual(Count, Dial.Rings, "each gauge rang once");
            Assert.AreEqual(Count, PurrShown.Played - played, "each line shown once was played once");
            Assert.AreEqual(0, PurrShown.Dropped);
            var some = SceneObjects.All<Dial>();
            Assert.AreEqual(Count, some.Length);
            for (var i = 0; i < some.Length; i += 997)
            {
                Assert.AreEqual(Limit, some[i].rang, "handed the level it rang at");
                Assert.AreEqual(1, some[i].rings);
                Assert.AreEqual(Limit, some[i].limit);
            }

            // Full: nothing changes, and no instance's line runs. For some frames yet the frame's pass stores the
            // class all the same (one found changed frame after frame is not compared for a while: the pass's own
            // rule, PurrIdentities.Unchanged), and each of those frames compares every instance's fields with their
            // copies. Then the pass finds the class as it was and stores nothing, and nothing of it is looked at.
            // (A gauge's float is still blended towards the tick it filled in for a few frames: those are waited out.)
            var settled = 0;
            for (int waited = 0, last = Dial.Sets; settled < 2 && waited < 600; waited++)
            {
                yield return null;
                settled = Dial.Sets == last ? settled + 1 : 0;
                last = Dial.Sets;
            }
            Assert.AreEqual(2, settled, "the gauges' lines kept true stop running once every gauge is full");
            Frame.Reset();
            PurrShown.TimedTicks = PurrShown.TimedWorst = 0;
            PurrShown.TimedPasses = 0;
            PurrShown.Timed = true;
            PurrIdentities.TimedTicks = 0;
            PurrIdentities.TimedPasses = 0;
            PurrIdentities.Timed = true;
            sets = Dial.Sets;
            var fills = PurrIdentities.Fills(typeof(Gauge));
            var storedFrames = 0;
            long storedShown = 0, storedFill = 0;
            var rests = false;
            for (var i = 0; i < 300 && !rests; i++)
            {
                yield return null;
                // (The runner's Update is the frame's first: what it did this frame is counted by now)
                var now = PurrIdentities.Fills(typeof(Gauge));
                rests = now == fills;
                if (rests) break;
                fills = now;
                storedFrames++;
                storedShown = PurrShown.TimedTicks;
                storedFill = PurrIdentities.TimedTicks;
            }
            Assert.IsTrue(rests, "a class nothing of which changes any more is found unchanged within 300 frames");
            var stored = storedShown * 1e6 / Stopwatch.Frequency / Math.Max(1, storedFrames);
            var storedFilled = storedFill * 1e6 / Stopwatch.Frequency / Math.Max(1, storedFrames);
            var storedMade = Frame.Allocated;
            Assert.AreEqual(sets, Dial.Sets, "with nothing changed, no line kept true ran in a frame that stored the class");
            Frame.Reset();
            PurrShown.TimedTicks = PurrShown.TimedWorst = 0;
            PurrShown.TimedPasses = 0;
            PurrIdentities.TimedTicks = 0;
            PurrIdentities.TimedPasses = 0;
            var scans = PurrShown.Scans(typeof(Gauge));
            for (var i = 0; i < 100; i++) yield return null;
            PurrShown.Timed = false;
            PurrIdentities.Timed = false;
            var sameFill = PurrIdentities.TimedTicks * 1e6 / Stopwatch.Frequency / Math.Max(1, PurrIdentities.TimedPasses);
            var sameFrames = PurrShown.TimedPasses;
            var same = PurrShown.TimedTicks * 1e6 / Stopwatch.Frequency / Math.Max(1, sameFrames);
            var sameMade = Frame.Allocated + storedMade;
            var sameApart = Frame.Apart;
            var sameWhole = Frame.Ticks * 1e6 / Stopwatch.Frequency / Math.Max(1, Frame.Frames);
            Assert.AreEqual(sets, Dial.Sets, "with nothing changed, no line kept true ran");
            Assert.AreEqual(fills, PurrIdentities.Fills(typeof(Gauge)), $"with nothing changed, none of {sameFrames} frames stored the class");
            Assert.AreEqual(scans, PurrShown.Scans(typeof(Gauge)), $"...and none compared one of its {Count} instances' fields with their copies");

            // The same again, for what it makes: the first frame that hears ten thousand events grows the lists that
            // hold a frame's events, once a game, as any list grows. The gauges are emptied to fill again (the same
            // entities on the same objects, so nothing is made or let go), and ring a second time.
            const int Again = 150; // Five seconds
            sets = Dial.Sets;
            played = PurrShown.Played;
            Flooding.Refill(Again);
            yield return Until(() => Dial.Sets - sets >= Count, 60, "every gauge to show its new limit");
            Assert.AreEqual(Count, Dial.Rings, "the gauges are filling again while their frames are measured");
            Frame.Reset();
            PurrShown.TimedTicks = PurrShown.TimedWorst = PurrShown.TimedOnce = 0;
            PurrShown.TimedPasses = 0;
            PurrShown.Timed = true;
            yield return Until(() => Dial.Rings >= 2 * Count, 120, "every gauge to fill and ring again");
            for (var i = 0; i < 3; i++) yield return null;
            PurrShown.Timed = false;
            var rungAgain = PurrShown.TimedOnce * 1e6 / Stopwatch.Frequency;
            var againMade = Frame.Allocated;
            var againApart = Frame.Apart;
            var againFrames = Frame.Frames;
            Assert.AreEqual(2 * Count, Dial.Rings, "each gauge rang a second time, once");
            Assert.AreEqual(Count, PurrShown.Played - played);
            Assert.AreEqual(0, PurrShown.Dropped);
            for (var i = 0; i < some.Length; i += 997)
            {
                Assert.AreEqual(Again, some[i].rang);
                Assert.AreEqual(2, some[i].rings);
            }
            Object.Destroy(start.gameObject);
            Object.Destroy(end.gameObject);
            Allocations.Done();

            // The same question asked by hand, as a game's own manager would: each gauge's two fields against copies
            // kept in arrays, in one loop
            var gauges = SceneObjects.All<Gauge>();
            var charges = new float[gauges.Length];
            var limits = new int[gauges.Length];
            for (var i = 0; i < gauges.Length; i++)
            {
                charges[i] = gauges[i].charge;
                limits[i] = gauges[i].limit;
            }
            // Once a frame over a hundred frames, as the generated scan runs: after the rest of the frame, with the
            // objects as cold as the frame left them. (A hundred rounds back to back measure the instructions alone,
            // with every object in the cache: said beside it, as `warm`.)
            var differ = 0;
            long cold = 0;
            for (var frame = 0; frame < 100; frame++)
            {
                yield return null;
                var from = Stopwatch.GetTimestamp();
                for (var i = 0; i < gauges.Length; i++)
                {
                    var gauge = gauges[i];
                    if (!gauge.charge.Equals(charges[i]) | gauge.limit != limits[i]) differ++;
                }
                cold += Stopwatch.GetTimestamp() - from;
            }
            var byHand = cold * 1e6 / Stopwatch.Frequency / 100;
            var began = Stopwatch.GetTimestamp();
            for (var round = 0; round < 100; round++)
            {
                for (var i = 0; i < gauges.Length; i++)
                {
                    var gauge = gauges[i];
                    if (!gauge.charge.Equals(charges[i]) | gauge.limit != limits[i]) differ++;
                }
            }
            var byHandWarm = (Stopwatch.GetTimestamp() - began) * 1e6 / Stopwatch.Frequency / 100;
            Assert.AreEqual(0, differ);
            // ...and a line shown once by hand: the object of each of ten thousand numbers found in a dictionary and
            // its method called, as a game's own manager would on hearing an event of its own for each
            var byNumber = new Dictionary<long, Dial>(some.Length);
            for (var i = 0; i < some.Length; i++) byNumber[i * 7919L] = some[i];
            began = Stopwatch.GetTimestamp();
            for (var i = 0; i < some.Length; i++)
            {
                if (byNumber.TryGetValue(i * 7919L, out var dial)) dial.Ring(Again);
            }
            var rungByHand = (Stopwatch.GetTimestamp() - began) * 1e6 / Stopwatch.Frequency;

            Debug.Log($"[measured] shown lines of {Count} objects, Unity {Application.unityVersion}: with every one's line kept true run each frame, {changed:F0} microseconds a frame over {changedFrames} frames ({ran:F0} lines run a frame; the frame's fill of their fields {changedFill:F0}; the runner's whole Update {changedWhole:F0}); " +
                      $"finding and playing {Count} lines shown once in one frame, {rung:F0} microseconds the first time and {rungAgain:F0} the second ({rungAgain * 1000 / Count:F0} nanoseconds a line, against {rungByHand * 1000 / Count:F0} for an object found in a dictionary and its method called by hand); with nothing changed and the class found unchanged, {same:F2} microseconds a frame over {sameFrames} frames (the frame's pass over the classes {sameFill:F1}; the runner's whole Update {sameWhole:F0}), and {stored:F1} in each of the {storedFrames} frames before those, which stored the class though nothing of it had changed (their fill {storedFilled:F0}), against {byHand:F1} for the same two comparisons an object written by hand in one loop, once a frame as the scan runs ({byHandWarm:F1} a round for a hundred rounds back to back, with every object in the cache)");
            if (!counts) Assert.Ignore($"Unity {Application.unityVersion} counts managed allocations in none of the ways known here, so what the frames made can't be measured: {Allocations.Tried}");
            Debug.Log($"[measured] shown lines of {Count} objects, Unity {Application.unityVersion}: {changedMade} {unit} while every line kept true ran{changedApart}{changedFound}; {rungMade} around the first frame that played {Count} lines shown once{rungApart}, whose events grow the frame's lists, and {againMade} over the {againFrames} frames around the second{againApart}; {sameMade} with nothing changed{sameApart}");
            Assert.AreEqual(0, changedMade, $"the runner's Update made {changedMade} {unit} over {changedFrames} frames that ran {Count} lines kept true each{changedFound}");
            Assert.Less(rungMade, 64, $"the runner's Update made {rungMade} {unit} around the first frame that played {Count} lines shown once: more than lists growing to hold them make");
            Assert.AreEqual(0, againMade, $"the runner's Update made {againMade} {unit} over {againFrames} frames in which {Count} gauges filled and rang again");
            Assert.AreEqual(0, sameMade, $"the runner's Update made {sameMade} {unit} over {sameFrames} frames with nothing changed");
        }
    }
}
