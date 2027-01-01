// The Hitboxes scene, played in Unity (Assets/Editor/HitboxesSetup.cs makes it): what a PurrAnimator's clips set of the match
// beside bones, a hitbox turned on by its object or its Enabled, a collider's size and Is Trigger, and a simulated class's
// fields, is in each tick as Unity's own Animator has it. That's a twin beside each figure, with the same controller, which
// goes tick by tick to the states and times the match was at, by the log that each figure's Hitter keeps; rays tell that both physics have it too. The scene is not in
// Build Settings, so it is opened by its path: an editor's test.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard.Tests
{
    public class HitboxesTests
    {
        const string Scene = "Assets/Scenes/Hitboxes.unity";

        PurrRunner runner;
        SimulationMode modeBefore;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            runner = Runners.Make();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            // Unity's physics steps with the match: by its own clock it would miss a swing that a slow frame has all of
            modeBefore = Physics.simulationMode;
            Physics.simulationMode = SimulationMode.Script;
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            Physics.simulationMode = modeBefore;
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        [UnityTest]
        public IEnumerator WhatClipsSetIsAsUnitysAnimatorHasIt() => Beside("On");

        // Where a state leaves what its own clips don't set as the one before had it
        [UnityTest]
        public IEnumerator WhatAStateLeavesIsAsUnitysAnimatorHasIt() => Beside("Off");

        static (string name, object value)[] Said(Hitting f) => new (string, object)[]
        {
            ("fist", f.fist), ("foot", f.foot), ("trigger", f.trigger), ("footSize", f.footSize), ("footUp", f.footUp), ("headSize", f.headSize),
            ("fistMet", f.fistMet), ("footMet", f.footMet), ("headMet", f.headMet), ("solidMet", f.solidMet),
            ("power", f.power), ("combo", f.combo), ("blocking", f.blocking), ("stance", f.stance), ("aimX", f.aim.x), ("aimY", f.aim.y), ("aimZ", f.aim.z)
        };

        IEnumerator Beside(string name)
        {
            var hitter = GameObject.Find(name).GetComponent<Hitter>();
            var unitys = GameObject.Find(name + "Twin").GetComponent<UnityHitter>();
            var (fist, twinsFist) = (hitter.transform.Find("Hips/Fist").GetComponent<Fist>(), unitys.fist.GetComponent<UnityFist>());
            var twin = new Twin(unitys.GetComponent<Animator>());
            var waited = Time.realtimeSinceStartup;
            while (!(hitter.TryGetComponent<PurrEntity>(out var view) && view.showing) || runner.packet.Tick < 4)
            {
                Assert.Less(Time.realtimeSinceStartup - waited, 20, $"Waited 20 seconds for {name} to be shown");
                yield return null;
            }
            var apart = Said(default).ToDictionary(l => l.name, _ => 0);
            var (ticks, blending, last) = (0, 0, 0);
            var said = new List<string>();
            var (was, on) = (false, false); // Whether the twin's fist was on, in the tick before and the one before that
            var still = Animator.StringToHash("Base Layer.Still"); // The state with no clip
            var alone = 0; // How many ticks it has been alone for
            // The state of each layer, how long its blend is, how much the layer over the first covers, and how long after the
            // last it comes. No blend is a whole number of ticks, whose last one rounding would decide. With Write Defaults off,
            // a layer that goes to an empty state stops the whole figure in Unity, which the match doesn't do
            var steps = new (string state, int layer, float blend, float cover, float after)[] { ("Jab", 0, 0, 0, 0.3f), ("Kick", 0, 0.31f, 0, 0.5f), ("Rest", 0, 0, 0, 0.6f), ("Guard", 1, 0, 1, 0.5f),
                ("Jab", 0, 0.21f, 1, 0.6f), ("None", 1, 0.21f, name == "On" ? 1 : 0, 0.8f), ("Still", 0, 0.21f, 0, 0.5f), ("Kick", 0, 0.31f, 0, 0.6f), ("Jab", 0, 0.41f, 0, 0.5f), ("Rest", 0, 0, 0, 0.45f),
                ("Jab", 0, 0, 0, 0.3f), ("Still", 0, 0.41f, 0, 0.5f), ("Jab", 0, 0.21f, 0, 0.6f), ("Kick", 0, 0, 0, 1.2f), ("Still", 0, 0, 0, 0.6f), (null, 0, 0, 0, 0.6f) };
            foreach (var (state, layer, blend, cover, after) in steps)
            {
                var (told, since) = (hitter.told, ticks);
                waited = Time.realtimeSinceStartup;
                while (ticks - since < after * Runners.TickRate) yield return Followed(state);
                if (state == null) break;
                Assert.IsTrue(runner.SendCommand("Yard.Hitter_Go", hitter.GetComponent<PurrEntity>().entity.id, new object[] { state, layer, blend, cover }));
                while (hitter.told == told) yield return Followed(state);
            }

            // The ticks since the last frame, each held to what Unity's own has in it
            object Followed(string state)
            {
                Assert.Less(Time.realtimeSinceStartup - waited, 20, $"Waited 20 seconds for {name} to go to {state}");
                var newest = hitter.log.Max(l => l.at);
                if (last == 0) last = newest - 1;
                Assert.Less(newest - last, hitter.log.Length, "the log has each tick since the last frame");
                for (; last < newest; last++)
                {
                    var found = hitter.log[(last + 1) % hitter.log.Length];
                    Assert.AreEqual(last + 1, found.at, "the log's tick");
                    twin.Follow(found);
                    Physics.Simulate(1f / Runners.TickRate);
                    ticks++;
                    if (found.first.next != 0 || found.over.next != 0) blending++;
                    // (an object a clip turns goes as with SetActive, which another class of the project's calls: from the next tick)
                    var has = unitys.Find();
                    (was, on, has.fist) = (on, has.fist, on);
                    var (shown, theirs) = (Said(found), Said(has));
                    alone = found.first.state == still && found.first.next == 0 ? alone + 1 : 0;
                    for (var i = 0; i < shown.Length; i++)
                    {
                        if (shown[i].value is float v ? Mathf.Abs(v - (float)theirs[i].value) < 0.003f : Equals(shown[i].value, theirs[i].value)) continue;
                        if (shown[i].name == "fistMet" && was != on) continue;
                        // (Unity's is a frame late as a state with no clip is left alone)
                        if (alone == 1 || (alone == 2 && shown[i].name.StartsWith("fist"))) continue;
                        // (the bones aren't left as they were: the bake says so of Write Defaults)
                        if (shown[i].name == "fistMet" && name == "Off" && (found.first.state == still || found.first.next == still)) continue;
                        if (apart[shown[i].name]++ < 12) said.Add($"tick {found.at}, before {state}: {shown[i].name} {shown[i].value}, Unity's {theirs[i].value}; {found.first.time:0.000} {found.first.blended:0.00}");
                    }
                }
                return null;
            }
            Debug.Log($"[measured] {name}: {ticks} ticks, {blending} of them in a blend; the fist {fist.swings} times on, {fist.rests} off and {fist.hits} hits, Unity's {twinsFist.swings}, {twinsFist.rests} and {twinsFist.hits}; apart {string.Join(", ", apart.Where(a => a.Value > 0).Select(a => $"{a.Key} {a.Value}"))}\n{string.Join("\n", said)}");
            Assert.Greater(blending, 40);
            Assert.IsEmpty(said, string.Join("\n", said));
            Assert.Greater(fist.swings, 3);
            Assert.AreEqual((twinsFist.swings, twinsFist.rests, twinsFist.hits), (fist.swings, fist.rests, fist.hits), "times on, times off and hits");
        }

        // A figure's twin, which Unity's Animator plays: it steps with the match, and goes where the match's has gone
        sealed class Twin
        {
            readonly Animator unitys;
            readonly (int state, int next)[] was = new (int, int)[2];
            readonly float[] time = new float[2];
            bool started;

            public Twin(Animator unitys)
            {
                this.unitys = unitys;
                unitys.enabled = false;
            }

            // By the calls the match's had before this tick's step, and a step as long. A state that Play or a cross fade has just
            // begun is where the match has it: a tick further on, as Unity's goes on from the next frame
            public void Follow(Hitting to)
            {
                unitys.SetLayerWeight(1, to.cover);
                var layers = new[] { to.first, to.over };
                for (var i = 0; i < 2; i++)
                {
                    var (its, state, next) = (layers[i], was[i].state, was[i].next);
                    if (!started || (its.state != state && its.state != next) || (next == 0 && its.state == state && its.time < time[i])) unitys.Play(its.state, i, its.time);
                    else if (its.next != 0 && its.next != next) unitys.CrossFadeInFixedTime(its.next, its.took, i, its.nextAt);
                    (was[i], time[i]) = ((its.state, its.next), its.time);
                }
                unitys.Update(started ? 1f / Runners.TickRate : 0);
                started = true;
                for (var i = 0; i < 2; i++)
                    Assert.AreEqual(layers[i].time, unitys.GetCurrentAnimatorStateInfo(i).normalizedTime, 0.001f, $"how far layer {i}'s state is at tick {to.at}");
            }
        }
    }
}
#endif
