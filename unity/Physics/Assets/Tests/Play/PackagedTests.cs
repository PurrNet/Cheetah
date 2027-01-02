// The Packaged scene, played in Unity (Assets/Editor/PackagedSetup.cs makes it): the prefabs of a package of the
// project's (Packages/com.studio.props) are the match's wherever the project uses them: placed in a scene, as what a
// prefab in Assets is a variant of, and spawned from a field.
// The scene is not in Build Settings (the match starts in the Physics scene), so it is opened by its path: an editor's test.

#if UNITY_EDITOR
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard.Tests
{
    public class PackagedTests
    {
        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode("Assets/Scenes/Packaged.unity", new LoadSceneParameters(LoadSceneMode.Single));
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
        public IEnumerator PrefabsOfAPackageAreTheMatchs()
        {
            var launcher = GameObject.Find("Launcher").GetComponent<Launcher>();
            Transform crate = GameObject.Find("Crate").transform, big = GameObject.Find("BigCrate").transform;
            var landed = false;
            float bounced = 0;
            var started = Time.realtimeSinceStartup;
            while (launcher.ticks < 60) // A second and a half: each falls for 0.65
            {
                if (Time.realtimeSinceStartup - started > 30) Assert.Fail($"Waited 30 seconds for the 60th tick: {launcher.ticks} so far");
                yield return null;
                if (launcher.ball == null) continue;
                var height = launcher.ball.transform.position.y;
                landed |= height < 1;
                if (landed) bounced = Mathf.Max(bounced, height);
            }
            Assert.AreEqual(0.5f, crate.position.y, 0.05f, "the package's crate lies on the floor");
            Assert.AreEqual(1, big.position.y, 0.05f, "and so does its variant, twice as large");
            StringAssert.StartsWith("Ball", launcher.ball.name, "the object made is of the package's prefab");
            Assert.IsTrue(landed, "the ball came down");
            Assert.Greater(bounced, 2, "and bounced, by the package's physics material");
            Assert.AreEqual(launcher.ballPrefab.gameObject, runner.PrefabNamed("UnityEngine.Prefabs.Packages.com_studio_props.Ball"), "which the game has by its package's name");
        }
    }
}
#endif
