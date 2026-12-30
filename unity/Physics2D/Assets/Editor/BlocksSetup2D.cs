using System.Collections.Generic;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Tilemaps;

namespace Yard2D.Editor
{
    // How the Blocks2D scene was made, through Unity's own API: bodies whose colliders a CompositeCollider2D merges, and one
    // of an EdgeCollider2D alone, the simulation's at x = 0 (Blocker2D) and Unity's own at x = 60 (UnityBlocker2D, every
    // object kept Unity's by UnityOnlyPhysics). On each, over a floor whose top is at y = 0: BlockTiles, a Grid with the body
    // and the composite, whose tilemap under it has three tiles and one on the first of them; BlockBoxes, two boxes of its
    // own, with Use Auto Mass and a composite of density 2; BlockOutline, a box merged into Outlines, which weigh nothing;
    // BlockEdge, a closed EdgeCollider2D with no composite; and BlockLift, three tiles on a Kinematic body that moves with
    // BlockRider on it. And BlockLevel, a level merged on the Static Rigidbody2D its composite requires, with BlockChild, a
    // body of its own, under it. Setup.Make makes it after the Tilemap2D scene, whose tile it has: `run.mjs --setup`, then
    // copy Assets/Scenes/Blocks2D.unity and its .meta back. Not in Build Settings: its tests open it by its path.
    public static class BlocksSetup2D
    {
        const string ScenePath = "Assets/Scenes/Blocks2D.unity";
        const string TilePath = "Assets/Tiles/Ground.asset";

        public static void Make()
        {
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var tile = AssetDatabase.LoadAssetAtPath<Tile>(TilePath); // (after the new scene, which unloads what nothing holds)
            foreach (var (prefix, x) in new[] { ("", 0f), ("Unity", 60f) })
            {
                var made = new List<GameObject>();
                GameObject Made(string name, float along, float up)
                {
                    var item = new GameObject(prefix + name);
                    item.transform.localPosition = new Vector3(x + along, up, 0);
                    made.Add(item);
                    return item;
                }
                // A box of the object's that its composite merges
                void Merged(GameObject on, Vector2 size, Vector2 offset)
                {
                    var box = on.AddComponent<BoxCollider2D>();
                    (box.size, box.offset) = (size, offset);
                    box.compositeOperation = Collider2D.CompositeOperation.Merge;
                }
                CompositeCollider2D Composite(GameObject on, RigidbodyType2D type, CompositeCollider2D.GeometryType geometry)
                {
                    var composite = on.AddComponent<CompositeCollider2D>(); // (which brings the Rigidbody2D it requires)
                    composite.geometryType = geometry;
                    on.GetComponent<Rigidbody2D>().bodyType = type;
                    return composite;
                }
                void Tiles(GameObject grid, params Vector3Int[] cells)
                {
                    grid.AddComponent<Grid>();
                    var map = new GameObject("Tilemap");
                    map.transform.SetParent(grid.transform, false);
                    var tilemap = map.AddComponent<Tilemap>();
                    map.AddComponent<TilemapRenderer>();
                    foreach (var cell in cells) tilemap.SetTile(cell, tile);
                    map.AddComponent<TilemapCollider2D>().compositeOperation = Collider2D.CompositeOperation.Merge;
                }

                Made("BlockFloor", 17, -0.5f).AddComponent<BoxCollider2D>().size = new Vector2(44, 1);
                var tiles = Made("BlockTiles", 0, 3);
                Composite(tiles, RigidbodyType2D.Dynamic, CompositeCollider2D.GeometryType.Polygons);
                tiles.GetComponent<Rigidbody2D>().mass = 6;
                Tiles(tiles, new Vector3Int(0, 0, 0), new Vector3Int(1, 0, 0), new Vector3Int(2, 0, 0), new Vector3Int(0, 1, 0));
                var boxes = Made("BlockBoxes", 8, 3);
                Merged(boxes, new Vector2(2, 1), Vector2.zero);
                Merged(boxes, new Vector2(1, 1), new Vector2(0.5f, 0.75f));
                var heavy = Composite(boxes, RigidbodyType2D.Dynamic, CompositeCollider2D.GeometryType.Polygons);
                boxes.GetComponent<Rigidbody2D>().useAutoMass = true;
                heavy.density = 2;
                var outline = Made("BlockOutline", 14, 3);
                Merged(outline, Vector2.one, Vector2.zero);
                Composite(outline, RigidbodyType2D.Dynamic, CompositeCollider2D.GeometryType.Outlines);
                outline.GetComponent<Rigidbody2D>().mass = 2;
                var edge = Made("BlockEdge", 18, 3);
                edge.AddComponent<EdgeCollider2D>().points = new[]
                {
                    new Vector2(-0.5f, -0.5f), new Vector2(0.5f, -0.5f), new Vector2(0.5f, 0.5f), new Vector2(-0.5f, 0.5f), new Vector2(-0.5f, -0.5f)
                };
                edge.AddComponent<Rigidbody2D>().mass = 3;
                var lift = Made("BlockLift", 24, 1);
                Composite(lift, RigidbodyType2D.Kinematic, CompositeCollider2D.GeometryType.Polygons);
                Tiles(lift, new Vector3Int(-1, 0, 0), new Vector3Int(0, 0, 0), new Vector3Int(1, 0, 0));
                var rider = Made("BlockRider", 24.5f, 2.5f);
                rider.AddComponent<BoxCollider2D>();
                rider.AddComponent<Rigidbody2D>();
                var level = Made("BlockLevel", 45, -0.5f);
                Merged(level, new Vector2(8, 1), Vector2.zero);
                Composite(level, RigidbodyType2D.Static, CompositeCollider2D.GeometryType.Polygons);
                var child = new GameObject(prefix + "BlockChild");
                child.transform.SetParent(level.transform, false);
                child.transform.localPosition = new Vector3(0, 3, 0);
                child.AddComponent<BoxCollider2D>();
                child.AddComponent<Rigidbody2D>();

                var code = Made("Blocker", 0, 0);
                if (prefix == "")
                {
                    var blocker = code.AddComponent<Blocker2D>();
                    (blocker.tiles, blocker.boxes, blocker.outline, blocker.edge, blocker.lift) = (tiles, boxes, outline, edge, lift);
                }
                else
                {
                    var blocker = code.AddComponent<UnityBlocker2D>();
                    (blocker.tiles, blocker.boxes, blocker.outline, blocker.edge, blocker.lift) = (tiles, boxes, outline, edge, lift);
                    foreach (var item in made) item.AddComponent<UnityOnlyPhysics>();
                }
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
