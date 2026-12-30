using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Tilemaps;

namespace Yard2D.Editor
{
    // How the Walls2D scene and its prefabs were made, through Unity's own API: levels of tiles that are prefabs. Wall2D is
    // a Grid with a Tilemap and a TilemapCollider2D under it, Merged2D the same with a CompositeCollider2D, and Room2D has a
    // Wall2D nested in it, a meter up. The scene has one of each, and a Wall2D with a tile painted over it there; its
    // Waller2D spawns one more of each. A crate a meter wide falls onto every one. The tile is the Tilemap2D scene's.
    // Setup.Make makes them after that scene, so `run.mjs --setup` does: copy Assets/Scenes/Walls2D.unity, Assets/Walls and
    // their .meta files back. Not in Build Settings: its tests open it by its path (Assets/Tests/Play/Walls2DTests.cs).
    public static class WallsSetup2D
    {
        const string ScenePath = "Assets/Scenes/Walls2D.unity";
        const string TilePath = "Assets/Tiles/Ground.asset";
        const string Folder = "Assets/Walls";

        public static void Make()
        {
            Directory.CreateDirectory(Folder);
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var tile = AssetDatabase.LoadAssetAtPath<Tile>(TilePath); // (after the new scene, which unloads what nothing holds)
            var wall = Wall("Wall2D", tile, false);
            var merged = Wall("Merged2D", tile, true);
            var holder = new GameObject("Room2D");
            var nested = (GameObject)PrefabUtility.InstantiatePrefab(wall, holder.transform);
            nested.transform.localPosition = new Vector3(0, 1, 0);
            var room = Saved(holder);

            Placed(wall, "PlacedWall", 0);
            var painted = Placed(wall, "PaintedWall", 40).GetComponentInChildren<Tilemap>();
            painted.SetTile(new Vector3Int(0, 0, 0), tile);
            painted.SetTile(new Vector3Int(1, 0, 0), tile);
            PrefabUtility.RecordPrefabInstancePropertyModifications(painted);
            Placed(room, "PlacedRoom", 80);
            Placed(merged, "PlacedMerged", 240);
            foreach (var (name, x) in new[] { ("PlacedWall", 0f), ("PaintedWall", 40f), ("PlacedRoom", 80f),
                                              ("SpawnedWall", 120f), ("SpawnedRoom", 160f), ("SpawnedMerged", 200f), ("PlacedMerged", 240f) })
            {
                var crate = new GameObject(name + "Crate");
                crate.transform.localPosition = new Vector3(x + 0.75f, 4.5f, 0);
                crate.AddComponent<BoxCollider2D>();
                crate.AddComponent<Rigidbody2D>();
            }
            var waller = new GameObject("Waller").AddComponent<Waller2D>();
            waller.wallPrefab = wall;
            waller.roomPrefab = room;
            waller.mergedPrefab = merged;
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        static GameObject Placed(GameObject prefab, string name, float x)
        {
            var placed = (GameObject)PrefabUtility.InstantiatePrefab(prefab);
            placed.name = name;
            placed.transform.localPosition = new Vector3(x, 0, 0);
            return placed;
        }

        // A floor of twelve tiles whose top is at y = 0, from 6 meters left of it to 6 right
        static GameObject Wall(string name, TileBase tile, bool merged)
        {
            var grid = new GameObject(name, typeof(Grid));
            var map = new GameObject("Tilemap");
            map.transform.SetParent(grid.transform, false);
            var tilemap = map.AddComponent<Tilemap>();
            map.AddComponent<TilemapRenderer>();
            for (var x = -6; x < 6; x++) tilemap.SetTile(new Vector3Int(x, -1, 0), tile);
            var collider = map.AddComponent<TilemapCollider2D>();
            if (merged)
            {
                map.AddComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Static;
                map.AddComponent<CompositeCollider2D>().geometryType = CompositeCollider2D.GeometryType.Polygons;
                collider.compositeOperation = Collider2D.CompositeOperation.Merge;
            }
            return Saved(grid);
        }

        static GameObject Saved(GameObject made)
        {
            var prefab = PrefabUtility.SaveAsPrefabAsset(made, $"{Folder}/{made.name}.prefab");
            Object.DestroyImmediate(made);
            return prefab;
        }
    }
}
