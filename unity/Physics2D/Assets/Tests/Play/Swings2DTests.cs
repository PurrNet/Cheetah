// The Swings2D scene, played in Unity (Assets/Editor/SwingsSetup2D.cs makes it): 2D colliders on the bones of figures a
// PurrAnimator plays are where the tick's pose has the bones, and so are the bones' own Transforms in simulated code. The
// scene is not in Build Settings, so it is opened by its path: an editor's test.

#if UNITY_EDITOR
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard2D.Tests
{
    public class Swings2DTests
    {
        const string Scene = "Assets/Scenes/Swings2D.unity";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Runners.Make();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        [UnityTest]
        public IEnumerator ABodysColliderGoesWithTheBoneItIsOn() => Swung("Boxer");

        [UnityTest]
        public IEnumerator AColliderWithNoBodyGoesWithTheBoneOfAFlippedFigure() => Swung("Turned");

        [UnityTest]
        public IEnumerator ABodyOnABoneGoesWithIt() => Swung("Armed");

        static IEnumerator Swung(string name)
        {
            var figure = GameObject.Find(name).GetComponent<Swinger2D>();
            var started = Time.realtimeSinceStartup;
            while (figure.ticks < 90)
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"Waited 20 seconds for {name}'s ticks: {figure.ticks}");
                yield return null;
            }
            var (ticks, met, beyond, left, bent) = (figure.ticks, figure.met, figure.beyond, figure.left, figure.bent);
            Debug.Log($"[measured] {name}: in {ticks} ticks its fist was met {met}, further out {beyond}, at its rest {left} of {bent}; the arm at most {figure.astray:F4} degrees off");
            Assert.Less(figure.astray, 0.05f, "the arm's Transform is this tick's pose");
            Assert.Greater(bent, 30, "the arm swung away from its rest");
            Assert.AreEqual(ticks, met, "ticks in which the fist's collider was where the pose has the fist");
            Assert.AreEqual(0, beyond, "ticks in which it was further out than the fist");
            Assert.AreEqual(0, left, "ticks in which it was still at the rest");
        }
    }
}
#endif
