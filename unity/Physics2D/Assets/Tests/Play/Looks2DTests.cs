// The Looks2D scene, played in Unity (Assets/Editor/LooksSetup2D.cs makes it): what a PurrAnimator's clips change that the
// match doesn't have, a sprite, a colour, an object turned on and a script's fields, is on screen as Unity's own Animator
// has it. That's a twin beside each figure, with the same controller, which goes frame by frame to the states and times the
// match is at. The scene is not in Build Settings, so it is opened by its path: an editor's test.

#if UNITY_EDITOR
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

namespace Yard2D.Tests
{
    public class Looks2DTests
    {
        const string Scene = "Assets/Scenes/Looks2D.unity";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            PurrRunner.ShowsUnseen = true;
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            runner = Runners.Make();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
            PurrRunner.ShowsUnseen = false;
        }

        [UnityTest]
        public IEnumerator LooksAreAsUnitysAnimatorHasThem() => Beside("On");

        // Where a state leaves what its own clips don't change as the one before had it
        [UnityTest]
        public IEnumerator LooksAStateLeavesAreAsUnitysAnimatorHasThem() => Beside("Off");

        [UnityTest]
        public IEnumerator TheFirstFrameHasTheStatesLooks()
        {
            var figure = new Figure(GameObject.Find("On"));
            yield return Shown(figure);
            while (figure.Object.GetComponent<PurrAnimator>().GetCurrentAnimatorStateInfo(0).fullPathHash == 0) yield return null; // (the match's first tick)
            Assert.That(figure.Sprite, Is.EqualTo("Look0").Or.EqualTo("Look1"), "Rest's sprite, and not the scene's");
        }

        // Turned off in the middle of a state and on in another, what that one doesn't change is the scene's again
        [UnityTest]
        public IEnumerator AFigureTurnedOffAndOnHasTheScenesLooksWhereItsStateHasNone()
        {
            var figure = new Figure(GameObject.Find("On"));
            yield return Shown(figure);
            yield return Told(figure, "Go", "Jab", 0, 0f);
            yield return new WaitForSeconds(0.4f);
            Assert.Less(figure.Color.g, 0.9f, "Jab's");
            yield return Told(figure, "Turn", false);
            while (figure.Object.activeSelf) yield return null;
            yield return Told(figure, "Go", "Rest", 0, 0f);
            yield return Told(figure, "Turn", true);
            while (!figure.Object.activeSelf) yield return null;
            Assert.AreEqual(1f, figure.Color.g, 0.001f, "in the frame it's back");
            Assert.That(figure.Sprite, Is.EqualTo("Look0").Or.EqualTo("Look1"), "in the frame it's back");
            yield return new WaitForSeconds(0.3f);
            Assert.AreEqual(1f, figure.Color.g, 0.001f);
            Assert.IsFalse(figure.Flash.activeSelf);
        }

        [UnityTest]
        public IEnumerator AFigureWithNoSuchCurvesHasNoAnimatorOfUnitys()
        {
            var figure = new Figure(GameObject.Find("Bare"));
            yield return Shown(figure);
            yield return new WaitForSeconds(0.2f);
            Assert.Greater(figure.Object.transform.Find("Hips").localPosition.y, 0, "its bone moves");
            Assert.IsFalse(figure.Object.TryGetComponent<Animator>(out _));
        }

        sealed class Figure
        {
            public readonly GameObject Object, Flash;
            public readonly SpriteRenderer Art;
            public readonly Heat2D Heat;

            public Figure(GameObject of)
            {
                Object = of;
                Flash = of.transform.Find("Flash").gameObject;
                Art = of.transform.Find("Art").GetComponent<SpriteRenderer>();
                Heat = Art.GetComponent<Heat2D>();
            }

            public string Sprite => Art.sprite != null ? Art.sprite.name : "none";
            public Color Color => Art.color;
        }

        // What a figure looks like
        static (string name, object value)[] Looks(Figure f) => new (string, object)[]
        {
            ("sprite", f.Sprite), ("red", f.Color.r), ("green", f.Color.g), ("blue", f.Color.b), ("flash", f.Flash.activeSelf), ("heat", f.Heat.heat / 10), ("lit", f.Heat.lit), ("mood", f.Heat.mood)
        };

        // Whether a frame between two ticks has what either has, or what's between
        static bool Between(object value, object a, object b, float near) =>
            value is float v ? v > Mathf.Min((float)a, (float)b) - near && v < Mathf.Max((float)a, (float)b) + near : Equals(value, a) || Equals(value, b);

        IEnumerator Shown(Figure figure)
        {
            var started = Time.realtimeSinceStartup;
            PurrEntity view;
            while (!(figure.Object.TryGetComponent(out view) && view.showing))
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"Waited 20 seconds for {figure.Object.name} to be shown");
                yield return null;
            }
        }

        IEnumerator Told(Figure figure, string command, params object[] with)
        {
            var heard = Tell(figure, command, with);
            while (!heard()) yield return null;
        }

        // Gives whether the match did it
        System.Func<bool> Tell(Figure figure, string command, params object[] with)
        {
            var looker = figure.Object.GetComponent<Poser2D>();
            var was = looker.told;
            Assert.IsTrue(runner.SendCommand("Yard2D.Poser2D_" + command, figure.Object.GetComponent<PurrEntity>().entity.id, with));
            var started = Time.realtimeSinceStartup;
            return () =>
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"Waited 20 seconds for {command}");
                return looker.told != was;
            };
        }

        IEnumerator Beside(string name)
        {
            var figure = new Figure(GameObject.Find(name));
            var twin = new Figure(GameObject.Find(name + "Twin"));
            var unitys = new Twin(twin.Object);
            yield return Shown(figure);
            var ours = figure.Object.GetComponent<PurrAnimator>();
            var apart = Looks(figure).ToDictionary(l => l.name, _ => 0);
            var (ticks, blending, frames, blended) = (0, 0, 0, 0);
            var said = new List<string>();
            var (before, later) = (Looks(twin), Looks(twin));
            // The state of each layer, how long its blend is, how much the layer over the first covers, and how long after the last
            // it comes: Jab turns the flash off in the first blend that leaves it, and on in the last. With Write Defaults off, a
            // layer that goes to an empty state stops the whole figure in Unity, bones and all, which the match doesn't do
            var steps = new (string state, int layer, float blend, float cover, float after)[] { ("Jab", 0, 0.3f, 0, 0), ("Glow", 0, 0.3f, 0, 0.6f), ("Rest", 0, 0, 0, 0.6f), ("Tint", 1, 0, 1, 0.6f),
                ("Jab", 0, 0.2f, 1, 0.6f), ("None", 1, 0.2f, name == "On" ? 1 : 0, 0.6f), ("Still", 0, 0.2f, 0, 0.6f), ("Rest", 0, 0.3f, 0, 0.6f), ("Glow", 0, 0, 0, 0.6f), ("Jab", 0, 0.4f, 0, 0.45f),
                ("Glow", 0, 0.4f, 0, 0.95f), ("Rest", 0, 0.3f, 0, 0.6f), (null, 0, 0, 0, 0.6f) };
            // (the first state of all has been on for a while: it's left in the middle of its round)
            while (Mathf.Abs(Mathf.Repeat(ours.GetCurrentAnimatorStateInfo(0).normalizedTime, 1) - 0.1f) > 0.05f) yield return null;
            var since = runner.packet.Tick;
            foreach (var (state, layer, blend, cover, after) in steps)
            {
                System.Func<bool> heard = null;
                while (true)
                {
                    yield return null;
                    // (the match does it ten ticks after it's told)
                    if (heard == null && (runner.packet.Tick - since) / (float)Runners.TickRate >= after - (state != null ? 0.25f : 0))
                    {
                        if (state == null) break;
                        heard = Tell(figure, "Soon", state, layer, blend, cover);
                    }
                    if (unitys.Follow(ours, runner.packet.Tick))
                    {
                        (before, later) = (later, Looks(twin));
                        ticks++;
                        if (ours.IsInTransition(0) || ours.IsInTransition(1)) (blending, blended) = (blending + 1, 2);
                        else blended--;
                    }
                    frames++;
                    var shown = Looks(figure);
                    for (var i = 0; i < shown.Length; i++)
                    {
                        // Where Write Defaults is off, Unity blends a value one of the two states doesn't set with what the
                        // last frame showed, so how it comes and goes is by the frame rate, and a switch's too, which is on
                        // for as long as anything is left: they're held to that after the blend alone, and to where a tick or
                        // so has it
                        if (Between(shown[i].value, before[i].value, later[i].value, name == "Off" ? 0.05f : 0.02f)) continue;
                        if (name == "Off" && blended > 0 && shown[i].value is float or bool) continue;
                        if (apart[shown[i].name]++ < 6)
                            said.Add($"before {state}, {shown[i].name} {shown[i].value}, Unity's {before[i].value} and {later[i].value}; {ours.GetCurrentAnimatorStateInfo(0).normalizedTime:0.000} {(ours.IsInTransition(0) ? ours.GetAnimatorTransitionInfo(0).normalizedTime : 0):0.00} alpha {runner.packet.Alpha:0.00}");
                    }
                    if (heard == null || !heard()) continue;
                    since = runner.packet.Tick;
                    break;
                }
            }
            Debug.Log($"[measured] {name}: {frames} frames, {ticks} ticks, {blending} of them in a blend; apart {string.Join(", ", apart.Select(a => $"{a.Key} {a.Value}"))}\n{string.Join("\n", said)}");
            Assert.Greater(blending, 50);
            foreach (var one in apart) Assert.LessOrEqual(one.Value, frames / 100, $"frames in which {one.Key} isn't as Unity's Animator has it:\n{string.Join("\n", said)}"); // (a key on the edge of a tick)
        }

        // A figure's twin, which Unity's Animator plays: it steps with the match, and goes where the match's has gone
        sealed class Twin
        {
            readonly Animator unitys;
            readonly (int state, int next)[] was = new (int, int)[2];
            uint tick;

            public Twin(GameObject of)
            {
                unitys = of.GetComponent<Animator>();
                unitys.enabled = false;
            }

            // Whether the match stepped since
            public bool Follow(PurrAnimator ours, uint now)
            {
                if (now == tick) return false;
                unitys.SetLayerWeight(1, ours.GetLayerWeight(1));
                // In small steps, as at a high frame rate: where a state leaves something as it was, what Unity leaves of it
                // is some frames behind the state that had it
                for (var i = 0; i < 16; i++) unitys.Update(tick == 0 ? 0 : (now - tick) / (16f * Runners.TickRate));
                tick = now;
                for (var layer = 0; layer < 2; layer++)
                {
                    var state = ours.GetCurrentAnimatorStateInfo(layer);
                    var next = ours.IsInTransition(layer) ? ours.GetNextAnimatorStateInfo(layer) : default;
                    var had = was[layer];
                    was[layer] = (state.fullPathHash, next.fullPathHash);
                    if (had == was[layer] || (next.fullPathHash == 0 && had.next == state.fullPathHash)) continue;
                    if (next.fullPathHash == 0 || (had.state != state.fullPathHash && had.next != state.fullPathHash))
                    {
                        unitys.Play(state.fullPathHash, layer, state.normalizedTime);
                        unitys.Update(0);
                    }
                    if (next.fullPathHash != 0)
                        unitys.CrossFadeInFixedTime(next.fullPathHash, ours.GetAnimatorTransitionInfo(layer).duration, layer, next.normalizedTime * next.length, ours.GetAnimatorTransitionInfo(layer).normalizedTime);
                    unitys.Update(0);
                }
                return true;
            }
        }
    }
}
#endif
