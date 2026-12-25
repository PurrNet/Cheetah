// The KeptMeshes scene, played in Unity (Assets/Editor/KeptMeshesSetup.cs makes it):
// MeshColliders whose meshes are kept in the scene's or a prefab's own file, as ProBuilder keeps its, which the editor
// exports by the file's guid and the mesh's fileID and the bake reads as a model's. Each beside its twin that
// UnityOnlyPhysics keeps Unity's own, on the same kept mesh, as the Physics scene's BallsOnMeshesRestAndRollAsUnitysOwnDo
// and AConvexCrateFallsAndRestsAsUnitysOwnDoes hold meshes of Unity's own: a ball rests on the scene's Plane within 2 cm
// of half a meter up and within 1 cm of its twin; one rolls 2 m of the scene's Cube in its twin's time (Rollers); a
// Convex crate rests within 2 cm of a quarter meter up, still turned within 2 degrees, within 1 cm of its twin; a ball
// rests on the KeptShelf prefab's instance, whose mesh is the prefab's, within 2 cm and within 1 cm of its twin. With no
// kept mesh in the simulation each of them falls through. The scene is not in Build Settings, so it is opened by its
// path: an editor's test.

#if UNITY_EDITOR
using System;
using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard.Tests
{
    public class KeptMeshesTests
    {
        const string Scene = "Assets/Scenes/KeptMeshes.unity";
        const string Shelf = "Assets/Prefabs/KeptShelf.prefab";

        PurrRunner runner;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            Assert.IsNotNull(GameObject.Find("KeptFloor"), "the KeptMeshes scene has its floor (Assets/Editor/KeptMeshesSetup.cs)");
            Assert.IsNull(Object.FindAnyObjectByType<PurrRunner>(), "the scene has no runner of its own");
            runner = Runners.Make();
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static bool Shown(GameObject item) => item.TryGetComponent<PurrEntity>(out var view) && view.showing;

        static IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        // Waits until `item` stays within a millimeter of where it is for half a second, by the clock
        static IEnumerator Resting(GameObject item, float seconds, string what)
        {
            var started = Time.realtimeSinceStartup;
            var at = item.transform.position;
            var still = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - still < 0.5f)
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what} to come to rest; it's at {item.transform.position}");
                yield return null;
                if (Vector3.Distance(at, item.transform.position) > 1e-3f)
                {
                    at = item.transform.position;
                    still = Time.realtimeSinceStartup;
                }
            }
        }

        static GameObject[] Twins(string name) => new[] { GameObject.Find(name), GameObject.Find(name + "Unity") };

        // The meshes are the scene's own and the prefab's: no model or mesh asset of their own
        [Test]
        public void TheMeshesAreKeptInTheSceneAndThePrefab()
        {
            foreach (var name in new[] { "KeptFloor", "KeptRamp", "KeptCrate" })
            {
                var mesh = GameObject.Find(name).GetComponent<MeshCollider>().sharedMesh;
                Assert.IsNotNull(mesh, $"{name}'s MeshCollider has its mesh");
                Assert.IsFalse(AssetDatabase.Contains(mesh), $"{name}'s mesh ({mesh.name}) is kept in the scene, no asset");
            }
            var shelf = GameObject.Find("KeptStand").GetComponent<MeshCollider>().sharedMesh;
            Assert.AreEqual(Shelf, AssetDatabase.GetAssetPath(shelf), "the stand's mesh is kept in the KeptShelf prefab");
        }

        [UnityTest]
        public IEnumerator BallsOnKeptMeshesRestAndRollAsUnitysOwnDo()
        {
            var rollers = Twins("KeptRoller");
            var balls = Twins("KeptBall");
            yield return Until(() => Shown(rollers[0]) && Shown(balls[0]), 30, "the match to show the balls on the kept meshes");
            Assert.IsNull(rollers[0].GetComponent<Rigidbody>(), "the simulation moves the roller");
            Assert.IsFalse(rollers[1].GetComponent<Rigidbody>().isKinematic, "Unity's own physics moves the other");
            yield return Rollers.RollAlike(runner, rollers, Twins("KeptRamp"), new Vector3(0, 1.4f, 2), Vector3.back, -1.5f, 0.5f, 9.5f, "the ramp's kept mesh");
            foreach (var ball in balls) yield return Resting(ball, 20, ball.name);
            foreach (var ball in balls)
            {
                Debug.Log($"[measured] kept meshes: {ball.name} rests at {ball.transform.position.ToString("F4")}");
                Assert.AreEqual(10.5f, ball.transform.position.y, 0.02f, $"{ball.name} rests on the scene's Plane, half a meter over it");
            }
            Assert.AreEqual(balls[1].transform.position.y, balls[0].transform.position.y, 0.01f, "the two rest as high");
        }

        [UnityTest]
        public IEnumerator AConvexCrateOfAKeptMeshRestsAsUnitysOwnDoes()
        {
            var crates = Twins("KeptCrate");
            Assert.IsTrue(crates[0].GetComponent<MeshCollider>().convex, "the crate's MeshCollider is Convex");
            yield return Until(() => Shown(crates[0]), 30, "the match to show the crate");
            Assert.IsNull(crates[0].GetComponent<Rigidbody>(), "the simulation moves the crate");
            foreach (var crate in crates) yield return Resting(crate, 20, crate.name);
            foreach (var crate in crates)
            {
                Debug.Log($"[measured] kept meshes: {crate.name} rests at {crate.transform.position.ToString("F4")}, turned {crate.transform.eulerAngles.ToString("F2")}");
                Assert.AreEqual(10.25f, crate.transform.position.y, 0.02f, $"{crate.name} rests on the scene's Plane, a quarter meter over it");
                Assert.Less(Quaternion.Angle(crate.transform.rotation, Quaternion.Euler(0, 45, 0)), 2f, $"{crate.name} lies as it fell, turned 45 degrees");
            }
            Assert.AreEqual(crates[1].transform.position.y, crates[0].transform.position.y, 0.01f, "the two rest as high");
        }

        [UnityTest]
        public IEnumerator ABallOnAPrefabsKeptMeshRestsAsUnitysOwnDoes()
        {
            var balls = Twins("KeptShelfBall");
            yield return Until(() => Shown(balls[0]), 30, "the match to show the ball over the prefab's instance");
            foreach (var ball in balls) yield return Resting(ball, 20, ball.name);
            foreach (var ball in balls)
            {
                Debug.Log($"[measured] kept meshes: {ball.name} rests at {ball.transform.position.ToString("F4")}");
                Assert.AreEqual(5.5f, ball.transform.position.y, 0.02f, $"{ball.name} rests on the prefab's Plane, half a meter over it");
            }
            Assert.AreEqual(balls[1].transform.position.y, balls[0].transform.position.y, 0.01f, "the two rest as high");
        }
    }
}
#endif
