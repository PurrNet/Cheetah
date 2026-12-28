// When the editor exports a scene's tilemaps' and composites' shapes again (PurrShapes2D, by PurrMeshes.Export as each
// build does): where the scene's file changed, or what the shapes were made with did, which each export names in the .txt
// beside it: a tile, or a prefab whose collider a composite merges. Nothing else the scene has opens it: an unrelated
// prefab, and by it its script and material. The scene is made here: a composite over a tilemap of two tiles and an
// instance of a prefab with a box, and beside them an instance of another prefab.

using System.Collections.Generic;
using System.IO;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.Tilemaps;

namespace Yard2D.EditorTests
{
    public class ShapesExportTests
    {
        const string Folder = "Assets/ShapesExport";
        const string ScenePath = Folder + "/Level.unity";
        const string TilePath = Folder + "/Floor.asset";
        const string LedgePath = Folder + "/Ledge.prefab";
        const string OtherPath = Folder + "/Other.prefab";
        const string Wanted = "Library/Purr/meshes/wanted.txt";

        string[] built;
        string export, first; // The export's path, and its shapes as the level is made
        readonly List<string> opened = new List<string>();

        void Opening(string path, OpenSceneMode mode) => opened.Add(path);

        [SetUp]
        public void TheLevelIsExported()
        {
            // purr writes the list as a build ends: built now, nothing writes it while a test has its own there
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
            built = File.Exists(Wanted) ? File.ReadAllLines(Wanted) : null;
            AssetDatabase.CreateFolder("Assets", "ShapesExport");
            var made = ScriptableObject.CreateInstance<Tile>();
            made.sprite = AssetDatabase.GetBuiltinExtraResource<Sprite>("UI/Skin/UISprite.psd");
            made.colliderType = Tile.ColliderType.Grid;
            AssetDatabase.CreateAsset(made, TilePath);
            foreach (var path in new[] { LedgePath, OtherPath })
            {
                var box = new GameObject(Path.GetFileNameWithoutExtension(path)).AddComponent<BoxCollider2D>();
                if (path == LedgePath) box.compositeOperation = Collider2D.CompositeOperation.Merge;
                PrefabUtility.SaveAsPrefabAsset(box.gameObject, path);
                Object.DestroyImmediate(box.gameObject);
            }
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var tile = AssetDatabase.LoadAssetAtPath<Tile>(TilePath); // (a new scene unloads what nothing holds)
            var map = new GameObject("Map", typeof(Grid), typeof(Tilemap), typeof(TilemapCollider2D));
            map.GetComponent<Tilemap>().SetTile(Vector3Int.zero, tile);
            map.GetComponent<Tilemap>().SetTile(new Vector3Int(3, 0, 0), tile);
            map.GetComponent<TilemapCollider2D>().compositeOperation = Collider2D.CompositeOperation.Merge;
            map.AddComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Static;
            var composite = map.AddComponent<CompositeCollider2D>();
            composite.geometryType = CompositeCollider2D.GeometryType.Polygons;
            var ledge = (GameObject)PrefabUtility.InstantiatePrefab(AssetDatabase.LoadAssetAtPath<GameObject>(LedgePath));
            ledge.transform.SetParent(map.transform, false);
            ledge.transform.localPosition = new Vector3(10, 0, 0);
            PrefabUtility.InstantiatePrefab(AssetDatabase.LoadAssetAtPath<GameObject>(OtherPath));
            // Merged with everything where it stands, as the editor's next frame would
            Physics2D.SyncTransforms();
            map.GetComponent<TilemapCollider2D>().ProcessTilemapChanges();
            composite.GenerateGeometry();
            Assert.IsTrue(EditorSceneManager.SaveScene(scene, ScenePath), "the scene is saved");
            var guid = AssetDatabase.AssetPathToGUID(ScenePath);
            var id = unchecked((long)GlobalObjectId.GetGlobalObjectIdSlow(composite).targetObjectId);
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            Directory.CreateDirectory(Path.GetDirectoryName(Wanted));
            File.WriteAllLines(Wanted, new[] { $"{guid} {id} shapes2d" });
            export = $"Library/Purr/meshes/{guid}_{id}";
            Assert.IsTrue(PurrMeshes.SceneChanged(), "a scene never exported has to be opened");
            Assert.AreEqual(1, PurrMeshes.Export(), "the composite's shapes are exported");
            first = Shapes;
            Assert.AreEqual(3, Count(first), "two tiles and the ledge:\n" + first);
            EditorSceneManager.sceneOpening += Opening;
            opened.Clear();
        }

        [TearDown]
        public void TheLevelGoes()
        {
            EditorSceneManager.sceneOpening -= Opening;
            if (built != null) File.WriteAllLines(Wanted, built);
            else File.Delete(Wanted);
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            AssetDatabase.DeleteAsset(Folder);
            File.Delete(export + ".shapes2d");
            File.Delete(export + ".txt");
        }

        string Shapes => File.ReadAllText(export + ".shapes2d");

        static int Count(string shapes) => shapes.Split('\n').Count(l => l.StartsWith("p "));

        void Unchanged(string why)
        {
            Assert.IsFalse(PurrMeshes.SceneChanged(), why);
            Assert.AreEqual(0, PurrMeshes.Export(), why);
            CollectionAssert.IsEmpty(opened, why);
        }

        void ExportedAgain(string why)
        {
            Assert.IsTrue(PurrMeshes.SceneChanged(), why);
            Assert.AreEqual(1, PurrMeshes.Export(), why);
            opened.Clear();
            Unchanged("once: " + why);
        }

        static void Change(string prefab, System.Action<GameObject> how)
        {
            var contents = PrefabUtility.LoadPrefabContents(prefab);
            how(contents);
            PrefabUtility.SaveAsPrefabAsset(contents, prefab);
            PrefabUtility.UnloadPrefabContents(contents);
        }

        [Test]
        public void ASceneIsntOpenedForWhatMakesNoShape()
        {
            Unchanged("nothing changed");
            Change(OtherPath, other => other.GetComponent<BoxCollider2D>().size = new Vector2(5, 5));
            Unchanged("a prefab whose collider merges into nothing changed");
            CollectionAssert.AreEquivalent(new[] { LedgePath, TilePath }, File.ReadAllLines(export + ".txt").Skip(1).Where(l => l.StartsWith("Assets/")), "what the shapes were made with");
        }

        // What Unity has of the composite in Play: a tile's collider as it is now, and a prefab's box as the scene was last
        // saved with it
        [Test]
        public void ACompositeIsExportedAsUnityHasItInPlay()
        {
            Change(LedgePath, ledge => ledge.GetComponent<BoxCollider2D>().size = new Vector2(5, 1));
            ExportedAgain("a prefab the composite merges changed");
            Assert.AreEqual(first, Shapes, "the composite keeps the ledge as the scene's file has it");

            var tile = AssetDatabase.LoadAssetAtPath<Tile>(TilePath);
            tile.colliderType = Tile.ColliderType.None;
            EditorUtility.SetDirty(tile);
            AssetDatabase.SaveAssets();
            ExportedAgain("the tile has no collider now");
            Assert.AreEqual(1, Count(Shapes), "only the ledge's shape is left:\n" + Shapes);
        }

        // A tile's file that's gone is still one the shapes are made with, so it's seen as it comes back: here with no
        // collider. Meanwhile the composite keeps its shapes, as Unity has it in Play
        [Test]
        public void ATilePutBackIsExportedAsItIs()
        {
            var (asset, meta) = (File.ReadAllText(TilePath), File.ReadAllText(TilePath + ".meta"));
            StringAssert.Contains("m_ColliderType: 2", asset, "the tile's collider is its cell's");
            AssetDatabase.DeleteAsset(TilePath);
            ExportedAgain("the tile's file is gone");
            Assert.AreEqual(first, Shapes, "the composite keeps its shapes");
            File.WriteAllText(TilePath, asset.Replace("m_ColliderType: 2", "m_ColliderType: 0"));
            File.WriteAllText(TilePath + ".meta", meta);
            AssetDatabase.Refresh();
            ExportedAgain("the tile's file is back");
            Assert.AreEqual(1, Count(Shapes), "only the ledge's shape is left:\n" + Shapes);
        }
    }
}
