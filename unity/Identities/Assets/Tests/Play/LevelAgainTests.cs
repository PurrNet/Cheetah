// The match loads a level alone (SceneManager.LoadScene in simulated code), the level again or another: the old one's
// objects are gone before the new one's wake, as Unity's own load of one scene has it. So a HUD or a music player with an
// "only one of me" check in its Awake (Assets/Game/Sign.cs, in the Attic and the Loft) finds none before it, and stays.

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
    public class LevelAgainTests
    {
        PurrRunner runner;

        static IEnumerator Until(Func<bool> done, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"Waited 20 seconds for {what}");
                yield return null;
            }
        }

        static AtticKeeper Keeper()
        {
            foreach (var one in SceneObjects.All<AtticKeeper>())
            {
                if (one.TryGetComponent<PurrEntity>(out var view) && view.showing) return one;
            }
            return null;
        }

        // The match loads `level` alone, which SceneManager.LoadScene finds by its name only in the build's list; the one it
        // is in already, by a restart
        void Open(string level)
        {
            if (level == SceneManager.GetActiveScene().name)
            {
                Keeper().Restart();
                return;
            }
            var asset = Array.FindIndex(runner.map.assets, one => one.scene && one.path == $"Assets/Scenes/{level}.unity");
            Assert.GreaterOrEqual(asset, 0, $"the build has {level}");
            Assert.IsTrue(runner.SendCommand("UnityEngine.OpenScene", default(PurrEntityId), new object[] { asset, true }));
        }

        [UnitySetUp]
        public IEnumerator PlayTheLoft()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode("Assets/Scenes/Loft.unity", new LoadSceneParameters(LoadSceneMode.Single));
            OwnRunners.Play();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            yield return Until(() => Keeper() != null && Keeper().ticks > 30, "the Loft's match");
            Assert.IsTrue(Sign.Instance != null);
            Sign.Heard.Clear();
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        [UnityTest]
        public IEnumerator TheOldLevelsObjectsAreGoneBeforeTheNewOnesWake([Values("Loft", "Attic")] string next)
        {
            var old = Keeper();
            var was = old.gameObject.scene;
            Open(next);
            yield return Until(() => Keeper() != null && Keeper() != old && !was.isLoaded && SceneManager.sceneCount == 1, "the next level alone");
            for (var i = 0; i < 5; i++) yield return null;
            CollectionAssert.AreEqual(new[] { "destroyed", "awake", "start" }, Sign.Heard);
            Alone(next);
        }

        // The level changed again before Unity has read the last one: the first is up until the third wakes, which finds
        // nothing of either
        [UnityTest]
        public IEnumerator ALevelLeftBeforeItWokeTakesNoPlace([Values("Loft", "Bells")] string between)
        {
            var old = Keeper();
            var was = old.gameObject.scene;
            Open(between);
            yield return Until(() => SceneManager.sceneCount > 1, "the level between to begin to load");
            Open("Attic");
            yield return Until(() => Keeper() != null && Keeper() != old && SceneManager.sceneCount == 1 && SceneManager.GetActiveScene().name == "Attic", "the Attic alone");
            for (var i = 0; i < 5; i++) yield return null;
            Assert.IsFalse(was.isLoaded);
            Assert.AreEqual("start", Sign.Heard[Sign.Heard.Count - 1], string.Join(", ", Sign.Heard));
            Assert.AreEqual("awake", Sign.Heard[Sign.Heard.Count - 2], "the Attic's Sign found no other: " + string.Join(", ", Sign.Heard));
            Alone("Attic");
        }

        static void Alone(string next)
        {
            Assert.IsTrue(Sign.Instance != null, "the level has its Sign");
            Assert.AreEqual(1, SceneObjects.All<Sign>(inactive: true).Length);
            Assert.AreEqual(1, SceneManager.sceneCount);
            Assert.AreEqual(next, SceneManager.GetActiveScene().name);
            Assert.IsTrue(Sign.Instance.lamp != null, "what it made as it woke is there");
            Assert.AreEqual(SceneManager.GetActiveScene(), Sign.Instance.lamp.scene, "...in its own level");
        }
    }
}
#endif
