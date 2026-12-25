// What the editor's export of meshes kept in a scene costs, and what a build pays where no mesh is (PurrMeshes.Export,
// which runs before and after every build). Both drive PurrMeshes.Export with a
// list of their own in Library/Purr/meshes/wanted.txt, the build's put back after.
// - A project with no kept mesh: the list the run's build made, less its kept meshes' lines (those of a scene or a
//   prefab), every export current, as each build finds it: 20 passes, the least and the median logged.
// - A scene of 100 MeshColliders, each with a mesh of its own kept in the scene, a copy of Unity's Sphere (515 points,
//   768 triangles), made and saved here, then closed, as a build finds a scene that isn't open. Five rounds of: the
//   first export of the 100 (no export there yet: the scene opened beside the others, its meshes found, each written,
//   the scene closed), then an export with nothing changed (the hash of what the scene depends on, each export's .txt
//   and date looked at). The least and the median of each logged as `[measured]` lines; nothing is checked of the
//   times, which are the machine's.

using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using Debug = UnityEngine.Debug;

namespace Yard.EditorTests
{
    public class KeptMeshExportMeasured
    {
        const string ScenePath = "Assets/Scenes/KeptMeasured.unity";
        const string Wanted = "Library/Purr/meshes/wanted.txt";
        const int Meshes = 100;
        const int Rounds = 5;

        string[] built;

        [SetUp]
        public void KeepTheBuildsList()
        {
            // The editor's own build of a change an earlier test made (an asset made or deleted) may be going on, and
            // purr writes the list as it ends: built now, nothing writes it while the test has its own there
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
            built = File.ReadAllLines(Wanted);
        }

        [TearDown]
        public void PutTheBuildsListBack()
        {
            File.WriteAllLines(Wanted, built);
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            if (File.Exists(ScenePath)) AssetDatabase.DeleteAsset(ScenePath);
        }

        static string Of(List<double> ms)
        {
            var sorted = ms.OrderBy(m => m).ToList();
            return $"least {sorted[0]:F2} ms, median {sorted[sorted.Count / 2]:F2} ms of {sorted.Count}";
        }

        static bool Kept(string line)
        {
            var path = AssetDatabase.GUIDToAssetPath(line.Split(' ')[0]);
            return path.EndsWith(".unity") || path.EndsWith(".prefab");
        }

        [Test]
        public void ExportingAProjectWithNoKeptMeshMeasured()
        {
            var lines = built.Where(l => !Kept(l)).ToArray();
            File.WriteAllLines(Wanted, lines);
            PurrMeshes.Export(); // Each current
            var unchanged = new List<double>();
            for (var round = 0; round < 20; round++)
            {
                var clock = Stopwatch.StartNew();
                Assert.AreEqual(0, PurrMeshes.Export(), "nothing is exported again where nothing changed");
                unchanged.Add(clock.Elapsed.TotalMilliseconds);
            }
            Debug.Log($"[measured] Export with no kept mesh ({lines.Length} lines: {lines.Count(l => l.Split(' ').Length == 2)} meshes), nothing changed: {Of(unchanged)}");
        }

        [Test]
        public void ExportingAHundredKeptMeshesMeasured()
        {
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var sphere = GameObject.CreatePrimitive(PrimitiveType.Sphere);
            var from = sphere.GetComponent<MeshFilter>().sharedMesh;
            Object.DestroyImmediate(sphere);
            var colliders = new List<MeshCollider>();
            for (var i = 0; i < Meshes; i++)
            {
                var item = new GameObject("Kept" + i);
                SceneManager.MoveGameObjectToScene(item, scene);
                item.transform.localPosition = new Vector3(i * 2, 0, 0);
                var c = item.AddComponent<MeshCollider>();
                c.sharedMesh = new Mesh { name = "KeptSphere" + i, vertices = from.vertices, triangles = from.triangles };
                colliders.Add(c);
            }
            Assert.IsTrue(EditorSceneManager.SaveScene(scene, ScenePath), "the scene is saved");
            var guid = AssetDatabase.AssetPathToGUID(ScenePath);
            // Each mesh's fileID, as the scene's file has it
            var ids = Regex.Matches(File.ReadAllText(ScenePath), @"--- !u!43 &(-?\d+)").Select(m => long.Parse(m.Groups[1].Value)).ToList();
            Assert.AreEqual(Meshes, ids.Distinct().Count(), "the scene keeps each mesh");
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single); // ...and closed, as a build finds it
            File.WriteAllLines(Wanted, ids.Select(id => $"{guid} {id}"));
            var exports = ids.Select(id => $"Library/Purr/meshes/{guid}_{id}").ToList();

            var first = new List<double>();
            var unchanged = new List<double>();
            try
            {
                for (var round = 0; round < Rounds; round++)
                {
                    foreach (var e in exports)
                    {
                        File.Delete(e + ".mesh");
                        File.Delete(e + ".txt");
                    }
                    var clock = Stopwatch.StartNew();
                    Assert.AreEqual(Meshes, PurrMeshes.Export(), "the 100 meshes are exported");
                    first.Add(clock.Elapsed.TotalMilliseconds);
                    clock.Restart();
                    Assert.AreEqual(0, PurrMeshes.Export(), "nothing is exported again where nothing changed");
                    unchanged.Add(clock.Elapsed.TotalMilliseconds);
                }
            }
            finally
            {
                foreach (var e in exports)
                {
                    File.Delete(e + ".mesh");
                    File.Delete(e + ".txt");
                }
            }
            Debug.Log($"[measured] Export of 100 meshes kept in a scene (515 points each), first: {Of(first)}");
            Debug.Log($"[measured] Export of 100 meshes kept in a scene, nothing changed: {Of(unchanged)}");
        }
    }
}
