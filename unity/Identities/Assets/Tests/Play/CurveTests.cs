// The Curves scene, played in Unity (Assets/Game/Grader.cs; the scene is Unity's own bytes, made by
// Assets/Editor/CurvesSetup.cs). A curve's and a gradient's keys as the Inspector set them are the build's, and the
// match works out Evaluate with its own math, the same bits on every machine: not Unity's bits, so each curve's and
// gradient's values the match gave are held against Unity's own Evaluate of the same object at the same times, and
// how far apart they are is logged and bounded.
// The scene is not in Build Settings, so it is opened by its path, which an editor does and a player doesn't: these
// are an editor's tests.

#if UNITY_EDITOR
using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Identities.Tests
{
    public class CurveTests
    {
        const string Scene = "Assets/Scenes/Curves.unity";

        PurrRunner runner;
        Grader grader;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            grader = Object.FindAnyObjectByType<Grader>();
            Assert.IsNotNull(grader, "the Curves scene has a Grader");
            PurrIdentities.RunnerForOpenScenes();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            var started = Time.realtimeSinceStartup;
            while (!(grader.graded == 1 && grader.curves != null && grader.curves.Count == Grader.Samples * 5 && grader.colors.Count == Grader.Samples * 8))
            {
                if (Time.realtimeSinceStartup - started > 30) Assert.Fail("Waited 30 seconds for the match to grade the curves");
                yield return null;
            }
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        // Where a curve's or a gradient's values are furthest apart, said
        readonly System.Text.StringBuilder said = new System.Text.StringBuilder();

        // The largest difference between the match's values of a curve and Unity's own, at the times the Grader took
        float Furthest(string name, int which, AnimationCurve curve)
        {
            float furthest = 0f, at = 0f, match = 0f, unity = 0f;
            for (int i = 0; i < Grader.Samples; i++)
            {
                float t = -2f + i / 16f, mine = grader.curves[i * 5 + which], theirs = curve.Evaluate(t);
                if (Math.Abs(mine - theirs) > furthest)
                    (furthest, at, match, unity) = (Math.Abs(mine - theirs), t, mine, theirs);
            }
            said.Append($" {name} {furthest:R} (at {at:R}: the match's {match:R}, Unity's {unity:R});");
            return furthest;
        }

        // ...and of a gradient's red, green, blue and alpha
        float Furthest(string name, int which, Gradient gradient)
        {
            float furthest = 0f, at = 0f, match = 0f, unity = 0f;
            for (int i = 0; i < Grader.Samples; i++)
            {
                var g = (i - 16) / 64f;
                var theirs = gradient.Evaluate(g);
                for (int c = 0; c < 4; c++)
                {
                    var mine = grader.colors[i * 8 + which * 4 + c];
                    if (Math.Abs(mine - theirs[c]) > furthest)
                        (furthest, at, match, unity) = (Math.Abs(mine - theirs[c]), g, mine, theirs[c]);
                }
            }
            said.Append($" {name} {furthest:R} (at {at:R}: the match's {match:R}, Unity's {unity:R});");
            return furthest;
        }

        [UnityTest]
        public IEnumerator EachCurveIsWithinItsBoundOfUnitysEvaluate()
        {
            said.Clear();
            var smooth = Furthest("smooth", 0, grader.smooth);
            var stepped = Furthest("stepped", 1, grader.stepped);
            var weighted = Furthest("weighted", 2, grader.weighted);
            var looped = Furthest("looped", 3, grader.looped);
            var bounced = Furthest("back and forth", 4, grader.bounced);
            Debug.Log($"Curves, the match's Evaluate against Unity's {Application.unityVersion}:{said}");
            // Their keys and ends are the Inspector's: a curve far off would be keys read wrong or a segment taken that
            // Unity doesn't take, not a rounding. Measured on 6000.0.85f2: 1.2e-7 smooth, 0 stepped, 8.6e-7 weighted
            // (Unity solves the cubic where the match halves), 2.4e-7 back and forth (the time brought in, rounded)
            Assert.That(smooth, Is.LessThanOrEqualTo(1e-6f), "a smooth curve, with tangents of its own");
            Assert.That(stepped, Is.EqualTo(0f), "stepped keys: each value a key's");
            Assert.That(weighted, Is.LessThanOrEqualTo(1e-5f), "weighted keys");
            Assert.That(looped, Is.LessThanOrEqualTo(1e-6f), "over its keys again past its ends");
            Assert.That(bounced, Is.LessThanOrEqualTo(1e-6f), "back and forth past its ends");
            yield return null;
        }

        [UnityTest]
        public IEnumerator EachGradientIsWithinItsBoundOfUnitysEvaluate()
        {
            said.Clear();
            var blended = Furthest("blended", 0, grader.blended);
            var steps = Furthest("fixed", 1, grader.steps);
            Debug.Log($"Gradients, the match's Evaluate against Unity's {Application.unityVersion}:{said}");
            // Measured on 6000.0.85f2: 6e-8 blended, 0 fixed
            Assert.That(blended, Is.LessThanOrEqualTo(1e-6f), "a blended gradient");
            Assert.That(steps, Is.EqualTo(0f), "a fixed one: each color a key's");
            yield return null;
        }
    }
}
#endif
