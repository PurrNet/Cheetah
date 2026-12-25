using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Tilemaps;

namespace Yard2D.Editor
{
    // How the Tilemap2D scene was made, through Unity's own API: five levels of
    // tiles, each a Tilemap with a TilemapCollider2D, as a 2D platformer's level is. The first alone; the second merged
    // by a CompositeCollider2D into polygons, with the Static Rigidbody2D the composite requires; the third merged into
    // outlines; the fourth set to merge into a composite that's turned off; the fifth set to merge (Composite Operation
    // Merge) with no composite to merge into. Over each a crate a meter wide, with a Rigidbody2D, falls onto it. Beside each level and its crate, 15
    // meters on, the same that UnityOnlyPhysics keeps Unity's, which the tests hold the simulation's to. The tile is
    // Unity's built-in UI sprite with a Collider Type of Grid: each tile's shape is its cell, whatever the sprite.
    // Setup.Make makes it after the Physics2D scene, so `run.mjs --setup` makes it: copy Assets/Scenes/Tilemap2D.unity,
    // Assets/Tiles and their .meta files back. Not in Build Settings: its tests open it by its path
    // (Assets/Tests/Play/Tilemap2DTests.cs).
    public static class TilemapSetup2D
    {
        const string ScenePath = "Assets/Scenes/Tilemap2D.unity";
        const string TilePath = "Assets/Tiles/Ground.asset";

        public static void Make()
        {
            System.IO.Directory.CreateDirectory("Assets/Scenes");
            System.IO.Directory.CreateDirectory("Assets/Tiles");
            AssetDatabase.Refresh();
            var tile = AssetDatabase.LoadAssetAtPath<Tile>(TilePath);
            if (tile == null)
            {
                tile = ScriptableObject.CreateInstance<Tile>();
                AssetDatabase.CreateAsset(tile, TilePath);
            }
            tile.sprite = AssetDatabase.GetBuiltinExtraResource<Sprite>("UI/Skin/UISprite.psd");
            tile.colliderType = Tile.ColliderType.Grid;
            EditorUtility.SetDirty(tile);
            AssetDatabase.SaveAssets();

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            tile = AssetDatabase.LoadAssetAtPath<Tile>(TilePath); // (a new scene unloads what nothing holds)
            foreach (var (name, x, merged, how) in new[] { ("Tiles", 0f, (CompositeCollider2D.GeometryType?)null, Composite.On),
                                                           ("Merged", 40f, CompositeCollider2D.GeometryType.Polygons, Composite.On),
                                                           ("Outlined", 80f, CompositeCollider2D.GeometryType.Outlines, Composite.On),
                                                           ("Unmerged", 120f, CompositeCollider2D.GeometryType.Polygons, Composite.Off),
                                                           ("Lone", 160f, (CompositeCollider2D.GeometryType?)null, Composite.None) })
            {
                foreach (var (prefix, beside) in new[] { ("", 0f), ("Unity", 15f) })
                {
                    var level = Level(prefix + name, new Vector2(x + beside, 0), tile, merged, how);
                    // A crate a meter wide 4 meters over the floor's top (at y = 0), across the seam of two tiles (a
                    // quarter of a meter past it): it falls and rests with its center half a meter up. Its corners are
                    // over the middle of a tile, not on a seam, where Unity's own crate on separate tiles was seen to
                    // catch and slide 0.39 m in one of two scenes made alike
                    var crate = new GameObject(prefix + name + "Crate");
                    crate.transform.localPosition = new Vector3(x + beside + 0.75f, 4.5f, 0);
                    crate.AddComponent<BoxCollider2D>();
                    crate.AddComponent<Rigidbody2D>();
                    if (prefix == "") continue;
                    level.AddComponent<UnityOnlyPhysics>();
                    crate.AddComponent<UnityOnlyPhysics>();
                }
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
            // Unity 6000.3's editor keeps a CompositeCollider2D on: neither `enabled = false` nor the saved m_Enabled
            // written through a SerializedObject turns it off. A file can still have one off (edited by hand or by a
            // merge, or saved so by another editor), which is what the bake reads: so the Unmerged levels' are written
            // off in the file, and Play loads the scene as it is
            var text = System.IO.File.ReadAllText(ScenePath);
            foreach (var composite in offComposites)
            {
                var id = unchecked((long)GlobalObjectId.GetGlobalObjectIdSlow(composite).targetObjectId);
                var head = $"--- !u!66 &{id}\n";
                var at = text.IndexOf(head, System.StringComparison.Ordinal);
                var on = at < 0 ? -1 : text.IndexOf("  m_Enabled: 1\n", at, System.StringComparison.Ordinal);
                if (on < 0) throw new System.InvalidOperationException($"the scene has no CompositeCollider2D {id} to turn off");
                text = text.Substring(0, on) + "  m_Enabled: 0\n" + text.Substring(on + "  m_Enabled: 1\n".Length);
            }
            offComposites.Clear();
            System.IO.File.WriteAllText(ScenePath, text);
            AssetDatabase.ImportAsset(ScenePath, ImportAssetOptions.ForceUpdate);
        }

        // The composites the scene's file has off (Composite.Off)
        static readonly System.Collections.Generic.List<CompositeCollider2D> offComposites = new System.Collections.Generic.List<CompositeCollider2D>();

        // What a level's composite is: on, turned off (its tilemap still set to merge), or none at all with the tilemap
        // set to merge
        enum Composite { On, Off, None }

        // A Grid at `at` with a Tilemap under it: a floor of twelve tiles whose top is at y = 0, from 6 meters left of
        // `at` to 6 right, and a step of two tiles on its right end. Merged by a CompositeCollider2D of `merged`'s
        // Geometry Type where it's given, turned off where `how` says Off; with None, the tilemap's Composite Operation
        // is Merge and the object has no composite and no Rigidbody2D
        static GameObject Level(string name, Vector2 at, TileBase tile, CompositeCollider2D.GeometryType? merged, Composite how)
        {
            var grid = new GameObject(name, typeof(Grid));
            grid.transform.localPosition = at;
            var map = new GameObject(name + "Tilemap");
            map.transform.SetParent(grid.transform, false);
            var tilemap = map.AddComponent<Tilemap>();
            map.AddComponent<TilemapRenderer>();
            for (var x = -6; x < 6; x++) tilemap.SetTile(new Vector3Int(x, -1, 0), tile);
            tilemap.SetTile(new Vector3Int(4, 0, 0), tile);
            tilemap.SetTile(new Vector3Int(5, 0, 0), tile);
            var collider = map.AddComponent<TilemapCollider2D>();
            if (merged is CompositeCollider2D.GeometryType type)
            {
                // The composite requires a Rigidbody2D, which a level's is Static
                map.AddComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Static;
                var composite = map.AddComponent<CompositeCollider2D>();
                composite.geometryType = type;
                collider.compositeOperation = Collider2D.CompositeOperation.Merge;
                if (how == Composite.Off) offComposites.Add(composite); // Written off in the file once it's saved (Make)
            }
            else if (how == Composite.None) collider.compositeOperation = Collider2D.CompositeOperation.Merge;
            return grid;
        }
    }
}
