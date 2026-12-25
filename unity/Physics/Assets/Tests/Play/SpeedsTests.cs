// The Speeds scene, played in Unity (Assets/Editor/SpeedsSetup.cs makes it): how fast the two
// of each lane came together, `collision.relativeVelocity`, is what Unity's own physics hands the same beside it,
// whichever way the one that comes is moved: thrown, slowed and pushed in the step that finds the touch, sent by
// MovePosition and MoveRotation, and a character's Move.
// The scene is not in Build Settings (the match starts in the Physics scene), so it is opened by its path, which an
// editor does and a player doesn't: an editor's test.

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

namespace Yard.Tests
{
    public class SpeedsTests
    {
        const string Scene = "Assets/Scenes/Speeds.unity";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("Sent"), "the Speeds scene has the Sent (Assets/Editor/SpeedsSetup.cs)");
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

        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        static (int heard, Vector3 met) Simulated(string name)
        {
            var item = GameObject.Find(name);
            if (item.TryGetComponent(out WalkingComer walker)) return (walker.heard, walker.met);
            var comer = item.GetComponent<Comer>();
            return (comer.heard, comer.met);
        }

        static UnityComer Unitys(string name) => GameObject.Find("Unity" + name).GetComponent<UnityComer>();

        [UnityTest]
        public IEnumerator TouchSpeedsAreUnitys()
        {
            yield return Until(() =>
            {
                for (var way = Comes.Thrown; way <= Comes.Walks; way++)
                    if (Simulated(way + "Crate").heard == 0 || Unitys(way + "Crate").heard == 0) return false;
                return true;
            }, 20, "every lane's two to touch, the simulation's and Unity's");
            // A frame shows a vector on its way between two ticks: read once the last touch's tick is behind it
            var thrown = GameObject.Find("Thrown").GetComponent<Comer>();
            var ticks = thrown.ticks;
            yield return Until(() => thrown.ticks >= ticks + 2, 20, "the last touch to be shown as it is");
            var others = "";
            for (var way = Comes.Thrown; way <= Comes.Walks; way++)
            {
                foreach (var name in new[] { way.ToString(), way + "Crate" })
                {
                    Vector3 mine = Simulated(name).met, unitys = Unitys(name).met;
                    Debug.Log($"[measured] {name}: the simulation's {mine:F4}, Unity's {unitys:F4}");
                    if (Vector3.Distance(mine, unitys) >= 0.05f) others += $"\n{name}: the simulation's {mine:F4}, Unity's {unitys:F4}";
                }
            }
            Assert.AreEqual("", others, "how fast the two of a lane came together is what Unity says of its own");
        }
    }
}
#endif
