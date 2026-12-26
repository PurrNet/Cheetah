// The Sweeps scene, played in Unity (Assets/Editor/SweepsSetup.cs makes it): what SweepTest and SweepTestAll of a
// PurrRigidbody answer in simulated code is what they answer of Unity's own Rigidbody beside it. The scene is not in
// Build Settings (the match starts in the Physics scene), so it is opened by its path, which an editor does and a player
// doesn't: an editor's test.

#if UNITY_EDITOR
using System.Collections;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;
using PurrRigidbody = PurrNet.Cheetah.PurrRigidbody;

namespace Yard.Tests
{
    public class SweepsTests
    {
        const string Scene = "Assets/Scenes/Sweeps.unity";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("Sweeper"), "the Sweeps scene has the Sweeper (Assets/Editor/SweepsSetup.cs)");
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

        // Within a hundredth of a meter, and of a normal: PhysX and Box3D each find where shapes meet by steps of their own
        [UnityTest]
        public IEnumerator ABodysSweepsAnswerAsUnitysOwn()
        {
            var mine = GameObject.Find("Sweeper").GetComponent<Sweeper>();
            var theirs = GameObject.Find("UnitySweeper").GetComponent<UnitySweeper>();
            var started = Time.realtimeSinceStartup;
            while (mine.ticks <= Sweeper.Asks + 2 || theirs.ticks <= Sweeper.Asks)
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail("Waited 20 seconds for both to ask");
                yield return null;
            }
            Assert.AreEqual(Sweeper.Ways, theirs.first.Count, "Unity's sweeps, all of them");
            Assert.AreEqual(Sweeper.Ways, mine.first.Count, "the simulation's sweeps, all of them");
            Assert.IsTrue(theirs.first.Any(d => d > 0) && theirs.first.Any(d => d < 0), "Unity's meet something one way and nothing another");
            var wrong = 0;
            for (var i = 0; i < Sweeper.Ways; i++)
            {
                var said = $"[measured] a body swept along {Sweeper.Way(i)}:";
                void Same(string what, float its, float unitys, float within = 0.01f)
                {
                    said += $" {what} {its:0.000}";
                    if (Mathf.Abs(its - unitys) < within) return;
                    said += $" (Unity's {unitys:0.000})";
                    wrong++;
                }
                void Faces(Vector3 its, Vector3 unitys)
                {
                    said += $" {its:0.00}";
                    if (Vector3.Distance(its, unitys) < 0.01f) return;
                    said += $" (Unity's {unitys:0.00})";
                    wrong++;
                }
                Same("first", mine.first[i], theirs.first[i]);
                Faces(mine.normals[i], theirs.normals[i]);
                Same("solid", mine.solid[i], theirs.solid[i]);
                Faces(mine.solidNormals[i], theirs.solidNormals[i]);
                Same("within 3 m", mine.near[i], theirs.near[i]);
                // Box3D's cast goes up to 5 mm into what it meets, which is further along a way that grazes it
                Same("all's distances", mine.sums[i], theirs.sums[i], 0.05f);
                Same("all", mine.all[i * 3], theirs.all[i * 3]);
                Same("solids", mine.all[i * 3 + 1], theirs.all[i * 3 + 1]);
                Same("all within 3 m", mine.all[i * 3 + 2], theirs.all[i * 3 + 2]);
                Debug.Log(said);
            }
            Assert.AreEqual(0, wrong, "answers of the simulation's sweeps that aren't Unity's own (logged)");
            // Plain C# isn't simulated code: the match's shapes aren't Unity's, and its sweep meets nothing
            var body = mine.GetComponent<PurrRigidbody>();
            Assert.IsFalse(body.SweepTest(Vector3.right, out _));
            Assert.IsEmpty(body.SweepTestAll(Vector3.right));
        }
    }
}
#endif
