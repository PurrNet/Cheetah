// The Made scene, played in Unity (Assets/Editor/MadeSetup.cs makes it): what code sets of a body on the lines after the
// Instantiate that made it, through a reference it keeps, is what the body starts with, and the reference stays. And a
// doll's limb hangs from its prefab's root, spawned as placed.
// The scene is not in Build Settings (the match starts in the Physics scene), so it is opened by its path: an editor's test.

#if UNITY_EDITOR
using System.Collections;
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
    public class MadeTests
    {
        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode("Assets/Scenes/Made.unity", new LoadSceneParameters(LoadSceneMode.Single));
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
        public IEnumerator BodiesAreWhatTheLinesAfterTheirSpawnSay()
        {
            var rink = GameObject.Find("Rink").GetComponent<Rink>();
            var started = Time.realtimeSinceStartup;
            while (rink.ticks < 60) // Half a second past the one the discs move for
            {
                if (Time.realtimeSinceStartup - started > 30) Assert.Fail($"Waited 30 seconds for the 60th tick: {rink.ticks} so far");
                yield return null;
            }
            Assert.AreEqual(2, rink.speedAtOnce, 0.0001f, "a speed set is read back on the next line");
            Held(rink.puck, "the puck", new Vector3(0, 5, 0), Vector3.zero, 0);
            Assert.IsTrue(rink.puck.isKinematic, "the puck is kinematic");
            Held(rink.thrown, "the disc thrown", new Vector3(0, 5, 10), new Vector3(2, 0, 0), 2);
            Held(rink.pushed, "the disc pushed", new Vector3(0, 5, 20), null, 3);
            Assert.AreEqual(4, rink.flungAtOnce, 0.0001f, "its own script's method runs on the line that calls it");
            Held(rink.flung, "the disc flung", new Vector3(0, 5, 30), new Vector3(4, 0, 0), 4);
        }

        // A doll's limb is on a PurrHingeJoint to the body of its prefab's root. In the one placed in the scene and in the one the
        // Rink spawns its own code has the hinge in every tick (Limb), connected to the root's body, and it swings about the
        // root, its arm as long throughout
        [UnityTest]
        public IEnumerator ALimbHangsFromTheRootOfItsPrefab([Values("PlacedDoll", "Doll(Clone)")] string name)
        {
            var started = Time.realtimeSinceStartup;
            Limb limb = null;
            float lowest = 0, longest = 0;
            while (limb == null || limb.transform.localPosition.x > -0.5f)
            {
                if (Time.realtimeSinceStartup - started > 30) Assert.Fail($"{name}'s limb didn't swing past its root in 30 seconds: {(limb ? "it's at " + limb.transform.localPosition.ToString("F3") : "there is none")}");
                yield return null;
                if (limb == null) limb = GameObject.Find(name) is GameObject doll ? doll.GetComponentInChildren<Limb>() : null;
                if (limb == null || limb.ticks == 0) continue;
                lowest = Mathf.Min(lowest, limb.transform.localPosition.y);
                longest = Mathf.Max(longest, Mathf.Abs(limb.transform.localPosition.magnitude - 1));
            }
            Assert.Less(longest, 0.02f, "the hinge keeps the limb on its arm");
            Assert.AreEqual(-1f, lowest, 0.05f, "it swings through the bottom, a meter under its root");
            Assert.AreEqual(limb.ticks, limb.held, "its code has its hinge, connected to the root's body, in every tick");
        }

        static void Held(PurrRigidbody body, string what, Vector3 from, Vector3? speed, float went)
        {
            Assert.IsTrue(body != null, what + " is kept");
            var disc = body.GetComponent<Disc>();
            Assert.Less(Vector3.Distance(from, disc.beganAt), 0.001f, $"{what} began at {disc.beganAt}");
            if (speed is Vector3 at) Assert.Less(Vector3.Distance(at, disc.beganSpeed), 0.001f, $"{what} began at a speed of {disc.beganSpeed}");
            var to = from + new Vector3(went, 0, 0);
            Assert.Less(Vector3.Distance(to, body.transform.position), 0.1f, $"{what} is at {body.transform.position:F3}, and should be at {to}");
        }
    }
}
#endif
