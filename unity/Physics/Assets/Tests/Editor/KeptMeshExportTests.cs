// The editor's export of meshes kept in a scene's or a prefab's own file (PurrMeshes and
// PurrKeptMeshes in the package's Editor), on the KeptMeshes scene and the KeptShelf prefab (Assets/Editor/
// KeptMeshesSetup.cs) as the run's build left them: the build lists each kept mesh by its file's guid and the mesh's
// fileID (Library/Purr/meshes/wanted.txt), and the editor exported each, the same points and triangles as the export of
// Unity's own Plane and Cube they were copied from. Then the export is made again, by PurrMeshes.Export as each build
// does, where it's missing, older than its file, of a file that changed, or of a scene open with changes not saved; and
// isn't, with no scene opened, where the file didn't change. A scene the export opens is closed after.

using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace Yard.EditorTests
{
    public class KeptMeshExportTests
    {
        const string ScenePath = "Assets/Scenes/KeptMeshes.unity";
        const string ShelfPath = "Assets/Prefabs/KeptShelf.prefab";
        const string Exports = "Library/Purr/meshes";
        const string Builtin = "0000000000000000e000000000000000"; // Unity's own meshes: the Plane 10209, the Cube 10202

        // The fileIDs of the meshes a file keeps, by their names, as Unity saved it
        static Dictionary<string, long> MeshesIn(string path)
        {
            var found = new Dictionary<string, long>();
            var text = File.ReadAllText(path);
            foreach (Match m in Regex.Matches(text, @"--- !u!43 &(-?\d+)\r?\nMesh:\r?\n(?:  .*\r?\n)*?  m_Name: (\w+)"))
                found[m.Groups[2].Value] = long.Parse(m.Groups[1].Value);
            return found;
        }

        static string Export(string guid, long id) => Path.Combine(Exports, $"{guid}_{id}.mesh");

        static string SceneGuid => AssetDatabase.AssetPathToGUID(ScenePath);
        static string ShelfGuid => AssetDatabase.AssetPathToGUID(ShelfPath);
        static long Plane => MeshesIn(ScenePath)["KeptPlane"];
        static long Shelf => MeshesIn(ShelfPath)["KeptShelfPlane"];

        [SetUp]
        public void NothingOpen()
        {
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            // The editor's own build of a change an earlier test made (a scene saved or deleted) may be going on, and
            // purr writes the list as it ends: built now, nothing writes it while a test reads it or has its own there
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
        }

        [TearDown]
        public void EveryExportCurrent()
        {
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            PurrMeshes.Export();
        }

        [Test]
        public void FirstPlaneExportPublishesOnlyTheRebuild()
        {
            // As on first open, the editor has neither the request nor the Plane to export before starting.
            var plane = Export(Builtin, 10209);
            var wanted = Path.Combine(Exports, "wanted.txt");
            var list = File.ReadAllBytes(wanted);
            var builds = PurrBuild.Builds;
            try
            {
                File.Delete(wanted);
                File.Delete(plane);
                // Drive both background passes directly. The batch test runner can hold editor updates.
                Assert.IsTrue(PurrBuild.Start());
                PurrBuild.FinishBackground();
                Assert.IsTrue(PurrMeshes.Owed, "the discovery pass requests a rebuild");
                Assert.AreEqual(builds, PurrBuild.Builds, "the discovery pass publishes no diagnostics");
                Assert.IsTrue(PurrBuild.Stale(), "the export queued the follow-up build");
                Assert.IsTrue(PurrBuild.Start());
                PurrBuild.FinishBackground();
                Assert.IsFalse(PurrMeshes.Owed);
                Assert.IsTrue(File.Exists(plane));
                Assert.AreEqual(builds + 1, PurrBuild.Builds, "the discovery pass never published its warnings");
                Assert.IsFalse(PurrBuild.HasErrors);
                Assert.IsTrue(PurrBuild.Messages.Any(m => m.text.Contains("Statue")), "the genuine collider warning remains");
                Assert.IsFalse(PurrBuild.Messages.Any(m => m.text.Contains("hasn't exported yet")));
            }
            finally
            {
                if (!File.Exists(wanted)) File.WriteAllBytes(wanted, list);
            }
        }

        [Test]
        public void TheBuildListsTheKeptMeshesAndTheEditorExportsThem()
        {
            var scene = MeshesIn(ScenePath);
            var shelf = MeshesIn(ShelfPath);
            Assert.That(scene.Keys, Is.EquivalentTo(new[] { "KeptPlane", "KeptCube" }), "the scene keeps the Plane's and the Cube's copies");
            Assert.That(shelf.Keys, Is.EquivalentTo(new[] { "KeptShelfPlane" }), "the prefab keeps a Plane's copy");
            StringAssert.Contains($"m_SourcePrefab: {{fileID: 100100000, guid: {ShelfGuid}", File.ReadAllText(ScenePath), "the scene has instances of the prefab");
            var wanted = File.ReadAllLines(Path.Combine(Exports, "wanted.txt"));
            foreach (var (guid, id, copyOf) in new[] { (SceneGuid, scene["KeptPlane"], 10209L), (SceneGuid, scene["KeptCube"], 10202L), (ShelfGuid, shelf["KeptShelfPlane"], 10209L) })
            {
                CollectionAssert.Contains(wanted, $"{guid} {id}", $"the build lists the mesh {id} kept in {AssetDatabase.GUIDToAssetPath(guid)}");
                Assert.IsTrue(File.Exists(Export(guid, id)), $"the editor exported the mesh {id} kept in {AssetDatabase.GUIDToAssetPath(guid)}");
                CollectionAssert.AreEqual(File.ReadAllBytes(Export(Builtin, copyOf)), File.ReadAllBytes(Export(guid, id)),
                    "the kept mesh's export is the same points and triangles as Unity's own it was copied from");
            }
        }

        [Test]
        public void AKeptMeshIsExportedAgainWhereItsStale()
        {
            var floor = Export(SceneGuid, Plane);
            var shelf = Export(ShelfGuid, Shelf);
            PurrMeshes.Export();
            Assert.IsTrue(File.Exists(floor) && File.Exists(shelf), "both are exported");

            // Nothing changed: not written again
            var written = File.GetLastWriteTimeUtc(floor);
            var shelfWritten = File.GetLastWriteTimeUtc(shelf);
            PurrMeshes.Export();
            Assert.AreEqual(written, File.GetLastWriteTimeUtc(floor), "a current export isn't written again");
            Assert.AreEqual(shelfWritten, File.GetLastWriteTimeUtc(shelf), "a current export of the prefab's isn't written again");

            // Missing: the scene, not loaded, is opened beside the others and closed after
            File.Delete(floor);
            File.Delete(shelf);
            PurrMeshes.Export();
            Assert.IsTrue(File.Exists(floor), "the scene's mesh is exported again");
            Assert.IsTrue(File.Exists(shelf), "the prefab's mesh is exported again");
            Assert.IsFalse(SceneManager.GetSceneByPath(ScenePath).isLoaded, "the scene the export opened is closed");

            // Older than its file
            foreach (var (export, file) in new[] { (floor, ScenePath), (shelf, ShelfPath) })
            {
                File.SetLastWriteTimeUtc(export, File.GetLastWriteTimeUtc(file).AddHours(-1));
                var aged = File.GetLastWriteTimeUtc(export);
                PurrMeshes.Export();
                Assert.Greater(File.GetLastWriteTimeUtc(export), aged, $"an export older than {file} is made again");
            }

            // Of what the file was (the first line beside it): the hash moved
            var beside = Path.ChangeExtension(floor, ".txt");
            var from = File.ReadAllText(beside);
            File.WriteAllText(beside, from.Replace(" kept ", " kept 0"));
            written = File.GetLastWriteTimeUtc(floor);
            PurrMeshes.Export();
            Assert.AreEqual(from, File.ReadAllText(beside), "an export of what its file was is made again");
            Assert.GreaterOrEqual(File.GetLastWriteTimeUtc(floor), written);

            // Open with changes not saved, which purr builds from (PurrUnsaved)
            var open = EditorSceneManager.OpenScene(ScenePath, OpenSceneMode.Single);
            EditorSceneManager.MarkSceneDirty(open);
            File.SetLastWriteTimeUtc(floor, File.GetLastWriteTimeUtc(floor).AddSeconds(-2));
            written = File.GetLastWriteTimeUtc(floor);
            PurrMeshes.Export();
            Assert.Greater(File.GetLastWriteTimeUtc(floor), written, "the mesh of a scene open with changes not saved is exported again");
            Assert.IsTrue(open.isLoaded && open.isDirty, "the scene stays open as it was");
        }

        // A mesh a script made this session, its scene saved and still open (as ProBuilder's is while it's edited):
        // exported from the open scene, as the build that read the saved file names it
        [Test]
        public void AMeshMadeThisSessionIsExportedFromItsOpenScene()
        {
            const string path = "Assets/Scenes/KeptNew.unity";
            var wanted = Path.Combine(Exports, "wanted.txt");
            var built = File.ReadAllLines(wanted);
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var cube = GameObject.CreatePrimitive(PrimitiveType.Cube);
            var from = cube.GetComponent<MeshFilter>().sharedMesh;
            Object.DestroyImmediate(cube);
            new GameObject("New").AddComponent<MeshCollider>().sharedMesh = new Mesh { name = "KeptNew", vertices = from.vertices, triangles = from.triangles };
            string export = null;
            try
            {
                Assert.IsTrue(EditorSceneManager.SaveScene(scene, path), "the scene is saved");
                var guid = AssetDatabase.AssetPathToGUID(path);
                var id = MeshesIn(path)["KeptNew"];
                export = Export(guid, id);
                File.WriteAllLines(wanted, new[] { $"{guid} {id}" });
                Assert.AreEqual(1, PurrMeshes.Export(), "the open scene's mesh is exported");
                CollectionAssert.AreEqual(File.ReadAllBytes(Export(Builtin, 10202)), File.ReadAllBytes(export), "as Unity's Cube it was copied from");
            }
            finally
            {
                File.WriteAllLines(wanted, built);
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                AssetDatabase.DeleteAsset(path);
                if (export != null)
                {
                    File.Delete(export);
                    File.Delete(Path.ChangeExtension(export, ".txt"));
                }
            }
        }

        // A scene's file with Windows line endings, as git checks one out on Windows: its colliders of an asset's mesh,
        // which name none of the file's, took seconds each to pass over, with the editor held up meanwhile
        [Test]
        public void AFileWithWindowsLineEndingsIsExportedAtOnce()
        {
            const string path = "Assets/Scenes/KeptWindows.unity";
            var wanted = Path.Combine(Exports, "wanted.txt");
            var built = File.ReadAllLines(wanted);
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var made = GameObject.CreatePrimitive(PrimitiveType.Cube);
            var cube = made.GetComponent<MeshFilter>().sharedMesh;
            Object.DestroyImmediate(made);
            new GameObject("Kept").AddComponent<MeshCollider>().sharedMesh = new Mesh { name = "KeptWindows", vertices = cube.vertices, triangles = cube.triangles };
            for (var i = 0; i < 4; i++) new GameObject("Asset's " + i).AddComponent<MeshCollider>().sharedMesh = cube;
            string export = null;
            try
            {
                Assert.IsTrue(EditorSceneManager.SaveScene(scene, path), "the scene is saved");
                var guid = AssetDatabase.AssetPathToGUID(path);
                var id = MeshesIn(path)["KeptWindows"];
                export = Export(guid, id);
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                File.WriteAllText(path, File.ReadAllText(path).Replace("\r\n", "\n").Replace("\n", "\r\n"));
                AssetDatabase.ImportAsset(path, ImportAssetOptions.ForceUpdate);
                File.WriteAllLines(wanted, new[] { $"{guid} {id}" });
                var clock = System.Diagnostics.Stopwatch.StartNew();
                Assert.AreEqual(1, PurrMeshes.Export(), "the scene's mesh is exported");
                Assert.Less(clock.Elapsed.TotalSeconds, 5, "...at once");
                CollectionAssert.AreEqual(File.ReadAllBytes(Export(Builtin, 10202)), File.ReadAllBytes(export), "as Unity's Cube it was copied from");
            }
            finally
            {
                File.WriteAllLines(wanted, built);
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                AssetDatabase.DeleteAsset(path);
                if (export != null)
                {
                    File.Delete(export);
                    File.Delete(Path.ChangeExtension(export, ".txt"));
                }
            }
        }

        // What the scene has changed (the prefab it has instances of, and that prefab's material), the scene's file not: its
        // meshes are in its file, so none is exported again and the scene isn't opened. With what the file names counted
        // too, a line changed in any script opened every such scene, one after another, before the scripts loaded
        [Test]
        public void ASceneIsntOpenedWhereOnlyWhatItHasChanged()
        {
            const string materialPath = "Assets/Prefabs/KeptTest.mat";
            var floor = Export(SceneGuid, Plane);
            PurrMeshes.Export();
            var written = File.GetLastWriteTimeUtc(floor);
            var opened = new List<string>();
            void Opening(string path, OpenSceneMode mode) => opened.Add(path);
            var contents = PrefabUtility.LoadPrefabContents(ShelfPath);
            var was = contents.transform.localScale;
            EditorSceneManager.sceneOpening += Opening;
            try
            {
                AssetDatabase.CreateAsset(new Material(Shader.Find("Hidden/Internal-Colored")), materialPath);
                contents.AddComponent<MeshRenderer>().sharedMaterial = AssetDatabase.LoadAssetAtPath<Material>(materialPath);
                contents.transform.localScale = new Vector3(0.3f, 2, 0.3f);
                PrefabUtility.SaveAsPrefabAsset(contents, ShelfPath);
                CollectionAssert.Contains(AssetDatabase.GetDependencies(ScenePath, true), materialPath, "the scene has the material by its prefab");
                Assert.IsFalse(PurrMeshes.SceneChanged(), "no scene has to be opened for what the prefab is now");
                PurrMeshes.Export();
                var material = AssetDatabase.LoadAssetAtPath<Material>(materialPath);
                material.renderQueue = 2222;
                EditorUtility.SetDirty(material);
                AssetDatabase.SaveAssets();
                Assert.IsFalse(PurrMeshes.SceneChanged(), "...nor for what its material is");
                PurrMeshes.Export();
                CollectionAssert.IsEmpty(opened, "the exports opened no scene");
                Assert.AreEqual(written, File.GetLastWriteTimeUtc(floor), "the scene's mesh isn't exported again");
            }
            finally
            {
                EditorSceneManager.sceneOpening -= Opening;
                Object.DestroyImmediate(contents.GetComponent<MeshRenderer>());
                contents.transform.localScale = was;
                PrefabUtility.SaveAsPrefabAsset(contents, ShelfPath);
                PrefabUtility.UnloadPrefabContents(contents);
                AssetDatabase.DeleteAsset(materialPath);
            }
        }

        // A scene's changes that weren't saved are let go of: the export made of them is no export of its file's mesh,
        // though the file is what it was and older than the export
        [Test]
        public void AnExportOfChangesLetGoOfIsMadeAgain()
        {
            var floor = Export(SceneGuid, Plane);
            PurrMeshes.Export();
            var saved = File.ReadAllBytes(floor);
            var open = EditorSceneManager.OpenScene(ScenePath, OpenSceneMode.Single);
            var mesh = open.GetRootGameObjects().SelectMany(g => g.GetComponentsInChildren<MeshCollider>()).Select(c => c.sharedMesh).First(m => m.name == "KeptPlane");
            mesh.vertices = mesh.vertices.Select(v => v * 2).ToArray();
            EditorSceneManager.MarkSceneDirty(open);
            PurrMeshes.Export();
            CollectionAssert.AreNotEqual(saved, File.ReadAllBytes(floor), "the open scene's mesh is exported as it's shown");
            Assert.IsFalse(PurrMeshes.SceneChanged(), "that export is of the scene as it's open");
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            Assert.IsTrue(PurrMeshes.SceneChanged(), "with the changes gone, it's of nothing there is");
            PurrMeshes.Export();
            CollectionAssert.AreEqual(saved, File.ReadAllBytes(floor), "the mesh is the file's again");
        }
    }
}
