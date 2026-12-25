// The Shades scene, played in Unity (Assets/Game/Shade.cs; the scene is Unity's own bytes, made by
// Assets/Editor/ShadesSetup.cs): a View that turns an entity's object off. The match
// decides whether an entity's object is active, so the runner turns the Lamp back on the frame after, and says so once,
// naming it, however many times the View turns it.
// The scene is not in Build Settings (the game starts in the Arena), so it is opened by its path, which an editor
// does and a player doesn't: these are an editor's tests.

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
    public class ShadesTests
    {
        const string Scene = "Assets/Scenes/Shades.unity";
        const string Said = "Purr: Lamp was turned off outside simulated code";

        PurrRunner runner;
        Shade shade;
        GameObject lamp;
        int said;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            said = 0;
            Application.logMessageReceived += Heard;
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            shade = Object.FindAnyObjectByType<Shade>();
            Assert.IsNotNull(shade, "the Shades scene has the Shade");
            lamp = shade.lamp;
            Assert.IsNotNull(lamp, "...whose lamp is the Lamp");
            Assert.IsNotNull(lamp.GetComponent<Mover>(), "...an entity's object");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            PurrIdentities.RunnerForOpenScenes();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(shade.gameObject) && Shown(lamp) && shade.ticks > 0, 30, "the match to show the Shade and the Lamp");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            Application.logMessageReceived -= Heard;
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        void Heard(string text, string stack, LogType type)
        {
            if (type == LogType.Warning && text.StartsWith(Said, StringComparison.Ordinal)) said++;
        }

        static bool Shown(GameObject item)
        {
            return item.TryGetComponent<PurrEntity>(out var view) && view.showing;
        }

        // Waits for `done`, by the clock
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
        public IEnumerator AViewThatTurnsAnEntitysObjectOffIsTurnedBackAndSaidOnce()
        {
            Assert.AreEqual(0, shade.turns, "the test starts before the View turns the Lamp");
            Assert.IsTrue(lamp.activeSelf, "the Lamp is on, as its entity is");
            yield return Until(() => shade.turns == 1, 30, "the View to turn the Lamp off");
            yield return Until(() => lamp.activeSelf, 2, "the runner to turn the Lamp back on");
            Assert.AreEqual(1, said, "the runner said it turned the Lamp back, naming it");
            yield return Until(() => shade.turns == 2, 30, "the View to turn the Lamp off again");
            yield return Until(() => lamp.activeSelf, 2, "the runner to turn it back on again");
            yield return null;
            Assert.AreEqual(1, said, "...and said so once");
        }
    }
}
#endif
