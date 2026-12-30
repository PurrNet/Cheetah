// The Walls2D scene, played in Unity (Assets/Editor/WallsSetup2D.cs makes it): levels of tiles that are prefabs, some
// placed in the scene (one with tiles painted over it there, one nested in another prefab, one merged by a
// CompositeCollider2D) and some spawned by the Waller's code as the match starts. A crate falls onto each and rests on its
// tiles. The scene is not in Build Settings, so it is opened by its path: an editor's test.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard2D.Tests
{
    public class Walls2DTests
    {
        const string Scene = "Assets/Scenes/Walls2D.unity";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("Waller"), "the Walls2D scene has its Waller (Assets/Editor/WallsSetup2D.cs)");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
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

        // Each crate falls from 4 meters over y = 0 and rests with its center half a meter over its level's tiles: at 0.5 on
        // a wall, and at 1.5 on the one painted over, whose tiles are one higher under it, and in a room, whose wall is a
        // meter up
        [UnityTest]
        public IEnumerator ACrateLandsOnEachPrefabsTiles()
        {
            var levels = new Dictionary<string, float>
            {
                ["PlacedWall"] = 0.5f, ["PaintedWall"] = 1.5f, ["PlacedRoom"] = 1.5f, ["PlacedMerged"] = 0.5f,
                ["SpawnedWall"] = 0.5f, ["SpawnedRoom"] = 1.5f,
#if UNITY_2023_1_OR_NEWER
                // (Unity 6 saved the prefab, and 2022.3 doesn't read which colliders it had its composite merge: Unity's own
                // composite has no shapes there either once it's spawned. PrefabShapesTests has one 2022.3 made)
                ["SpawnedMerged"] = 0.5f,
#endif
            };
            var failed = new List<string>();
            foreach (var pair in levels)
            {
                var crate = GameObject.Find(pair.Key + "Crate");
                Assert.IsNull(crate.GetComponent<Rigidbody2D>(), $"{pair.Key}Crate's body is the simulation's");
                // Until it has fallen, and then rested half a second or gone through
                var started = Time.realtimeSinceStartup;
                var at = crate.transform.position;
                var still = started;
                while (at.y > -5 && (at.y > 3 || Time.realtimeSinceStartup - still < 0.5f))
                {
                    if (Time.realtimeSinceStartup - started > 30) Assert.Fail($"Waited 30 seconds for {pair.Key}Crate to land; it's at {at}");
                    yield return null;
                    if (Vector3.Distance(at, crate.transform.position) <= 1e-3f) continue;
                    at = crate.transform.position;
                    still = Time.realtimeSinceStartup;
                }
                if (Mathf.Abs(at.y - pair.Value) > 0.005f) failed.Add($"{pair.Key}Crate rests at y {pair.Value}; it's at {at.y}");
            }
            Assert.IsEmpty(failed, string.Join("\n", failed));
        }
    }
}
#endif
