// The shapes the editor exports of tilemaps and composites that are prefabs' (PurrShapes2D), as a build asks for them: each
// prefab's own, for what code spawns, and each place one is an instance, in another prefab or a scene, where its tiles may
// be painted over. purr names each by its file and its ID there (add_instance_ids in compiler/cli/unity_assets.c), and the
// editor has to find a collider by the same ID: one that isn't found would be exported and built for again and again. The
// prefabs and the scene are made here: a wall of one tile, a room with that wall nested in it, a variant of it with a
// second tile, one merged by a composite, and one saved inactive; and a level with one of each, a wall with three tiles
// and an inactive wall.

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
    public class PrefabShapesTests
    {
        const string Folder = "Assets/PrefabShapes";
        const string Exports = "Library/Purr/meshes";

        static string At(string name) => $"{Folder}/{name}";

        // Once for them all, as each build takes seconds: the first two tests change nothing
        [OneTimeSetUp]
        public void TheGameIsBuilt()
        {
            AssetDatabase.CreateFolder("Assets", "PrefabShapes");
            var made = ScriptableObject.CreateInstance<Tile>();
            made.sprite = AssetDatabase.GetBuiltinExtraResource<Sprite>("UI/Skin/UISprite.psd");
            made.colliderType = Tile.ColliderType.Grid;
            AssetDatabase.CreateAsset(made, At("Floor.asset"));
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            GameObject Wall(string name)
            {
                var grid = new GameObject(name, typeof(Grid));
                var map = new GameObject("Tilemap", typeof(Tilemap), typeof(TilemapCollider2D));
                map.transform.SetParent(grid.transform, false);
                Paint(grid, 0);
                return grid;
            }
            var wall = Saved(Wall("Wall"));
            var holder = new GameObject("Room");
            PrefabUtility.InstantiatePrefab(wall, holder.transform);
            var room = Saved(holder);
            var tall = Placed(wall, "Tall");
            Paint(tall, 3);
            var variant = Saved(tall);
            Assert.AreEqual(PrefabAssetType.Variant, PrefabUtility.GetPrefabAssetType(variant), "Tall is a variant of Wall");
            var merged = Wall("Merged");
            var tiles = merged.GetComponentInChildren<TilemapCollider2D>();
            tiles.gameObject.AddComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Static;
            tiles.gameObject.AddComponent<CompositeCollider2D>().geometryType = CompositeCollider2D.GeometryType.Polygons;
            tiles.compositeOperation = Collider2D.CompositeOperation.Merge;
            var composite = Saved(merged);
            var asleep = Wall("Asleep");
            asleep.SetActive(false);
            Saved(asleep);

            Placed(wall, "PlacedWall");
            Placed(room, "PlacedRoom");
            Placed(variant, "PlacedTall");
            Placed(composite, "PlacedMerged");
            Paint(Placed(wall, "PlacedPainted"), 3, 6);
            Placed(wall, "PlacedInactive").SetActive(false);
            Assert.IsTrue(EditorSceneManager.SaveScene(scene, At("Level.unity")), "the scene is saved");
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
        }

        [OneTimeTearDown]
        public void TheFolderGoes()
        {
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            foreach (var line in Wanted())
            {
                File.Delete(ExportOf(line) + ".shapes2d");
                File.Delete(ExportOf(line) + ".txt");
            }
            AssetDatabase.DeleteAsset(Folder);
            Assert.IsTrue(PurrBuild.Now(), "the game builds without them, as what runs next finds it");
        }

        static void Paint(GameObject grid, params int[] at)
        {
            var map = grid.GetComponentInChildren<Tilemap>(true);
            var tile = AssetDatabase.LoadAssetAtPath<Tile>(At("Floor.asset"));
            foreach (var x in at) map.SetTile(new Vector3Int(x, 0, 0), tile);
            if (PrefabUtility.IsPartOfPrefabInstance(map)) PrefabUtility.RecordPrefabInstancePropertyModifications(map);
        }

        static GameObject Saved(GameObject made)
        {
            var prefab = PrefabUtility.SaveAsPrefabAsset(made, At(made.name + ".prefab"));
            Object.DestroyImmediate(made);
            return prefab;
        }

        static GameObject Placed(GameObject prefab, string name)
        {
            var placed = (GameObject)PrefabUtility.InstantiatePrefab(prefab);
            placed.name = name;
            return placed;
        }

        // The lines of what purr asked for that are of the folder's files
        static List<string> Wanted() => File.ReadAllLines(Exports + "/wanted.txt").Where(l => l.EndsWith(" shapes2d")
            && AssetDatabase.GUIDToAssetPath(l.Split(' ')[0]).StartsWith(Folder + "/")).ToList();

        static string ExportOf(string line) => $"{Exports}/{line.Split(' ')[0]}_{line.Split(' ')[1]}";

        // How many shapes each collider purr asked for of a file has, the fewest first ("none" for one with no export)
        static string Shapes(string name) => string.Join(" ", Wanted()
            .Where(l => AssetDatabase.GUIDToAssetPath(l.Split(' ')[0]) == At(name))
            .Select(l => File.Exists(ExportOf(l) + ".shapes2d") ? File.ReadAllLines(ExportOf(l) + ".shapes2d").Count(s => s.StartsWith("p ")).ToString() : "none")
            .OrderBy(s => s));

        static void NothingIsOwed(string why)
        {
            Assert.IsFalse(PurrMeshes.SceneChanged(), why);
            Assert.AreEqual(0, PurrMeshes.Export(), why);
        }

        [Test, Order(1)]
        public void EachPlaceIsExportedByTheIdPurrGivesIt()
        {
            Assert.AreEqual("1", Shapes("Wall.prefab"), "the wall's tile");
            Assert.AreEqual("1", Shapes("Room.prefab"), "the wall nested in the room");
            Assert.AreEqual("2", Shapes("Tall.prefab"), "the variant's two tiles");
            Assert.AreEqual("1", Shapes("Merged.prefab"), "the composite, and not the tilemap it merges");
            Assert.AreEqual("1", Shapes("Asleep.prefab"), "one saved inactive");
            Assert.AreEqual("1 1 1 1 2 3", Shapes("Level.unity"), "the wall, the room's, the merged and the inactive one, the variant, and the painted one");
            NothingIsOwed("purr has every export it asked for");
        }

        [Test, Order(3)]
        public void ATileAddedToAPrefabIsInEveryPlaceOfIt()
        {
            var contents = PrefabUtility.LoadPrefabContents(At("Wall.prefab"));
            Paint(contents, 9);
            PrefabUtility.SaveAsPrefabAsset(contents, At("Wall.prefab"));
            PrefabUtility.UnloadPrefabContents(contents);
            Assert.IsTrue(PurrMeshes.SceneChanged(), "the wall changed");
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
            Assert.AreEqual("2", Shapes("Wall.prefab"), "the wall has its new tile");
            Assert.AreEqual("2", Shapes("Room.prefab"), "and so does the room's");
            NothingIsOwed("each was exported once");
        }

        // The tile's own file says whether it collides, and no prefab's or scene's does: seen in a scene that's open too, as
        // the level is here, which has nothing to save after
        [Test, Order(4)]
        public void ATileThatChangedIsExportedAgain()
        {
            var scene = EditorSceneManager.OpenScene(At("Level.unity"), OpenSceneMode.Single);
            var tile = AssetDatabase.LoadAssetAtPath<Tile>(At("Floor.asset"));
            tile.colliderType = Tile.ColliderType.None;
            EditorUtility.SetDirty(tile);
            AssetDatabase.SaveAssets();
            Assert.IsTrue(PurrMeshes.SceneChanged(), "the tile has no collider now");
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
            foreach (var name in new[] { "Wall", "Room", "Tall", "Merged", "Asleep" }) Assert.AreEqual("0", Shapes(name + ".prefab"), name);
            Assert.AreEqual("0 0 0 0 0 0", Shapes("Level.unity"), "the open level's");
            Assert.IsFalse(scene.isDirty, "the scene has nothing to save");
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            NothingIsOwed("each was exported once");
        }

        // An inactive object is made active while its shapes are read, and the scene someone has open is left as it was
        [Test, Order(2)]
        public void AnOpenSceneIsLeftAsItWas()
        {
            var scene = EditorSceneManager.OpenScene(At("Level.unity"), OpenSceneMode.Single);
            var lines = Wanted().Where(l => AssetDatabase.GUIDToAssetPath(l.Split(' ')[0]) == At("Level.unity")).ToList();
            foreach (var line in lines) File.Delete(ExportOf(line) + ".shapes2d");
            Assert.AreEqual(lines.Count, PurrMeshes.Export(), "the level's are exported again");
            Assert.AreEqual("1 1 1 1 2 3", Shapes("Level.unity"));
            Assert.IsFalse(scene.isDirty, "the scene has nothing to save");
            Assert.IsFalse(scene.GetRootGameObjects().First(o => o.name == "PlacedInactive").activeSelf, "the inactive wall is inactive still");
            Assert.AreEqual(1, SceneManager.sceneCount, "no other scene is left open");
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        }

        // A file the last build asked for and that's gone since is no warning: the next build asks for it no more
        [Test, Order(5)]
        public void ADeletedFileIsntWarnedOf()
        {
            foreach (var name in new[] { "Level.unity", "Room.prefab" })
            {
                Assert.IsNotEmpty(Shapes(name), $"purr asked for {name}'s");
                AssetDatabase.DeleteAsset(At(name));
            }
            var said = new List<string>();
            void Hear(string message, string stack, LogType type) => said.Add(message);
            Application.logMessageReceived += Hear;
            try
            {
                PurrMeshes.Export();
            }
            finally
            {
                Application.logMessageReceived -= Hear;
            }
            CollectionAssert.IsEmpty(said.Where(s => s.StartsWith("purr: ")));
        }
    }
}
