using System.Collections.Generic;
using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Tilemaps;

namespace Yard2D.Editor
{
    // How the Switches2D scene was made, through Unity's own API: the simulation's at x = 0
    // (Shutter2D) and Unity's own at x = 40 (UnityShutter2D, every object kept Unity's by UnityOnlyPhysics). On each: a
    // floor whose top is at y = 0; a SwitchWall 2 up with a box a meter across and, 3 meters along, a PolygonCollider2D in
    // the shape of a U, which is several convex pieces; its child SwitchKnob 6 along, a box; a SwitchTiles 9 along, a
    // Tilemap of three tiles whose TilemapCollider2D is off; a SwitchLedge 14 along, a one-way platform of two boxes 3
    // meters apart; a crate dropped over each, SwitchCrate0 to 5 (the last two the platform's); and a SwitchRope 20 along,
    // a ball half a meter under where a DistanceJoint2D of 2 that is off would hold it, which its own class turns on
    // (Catcher2D, UnityCatcher2D). But for that one, only the code's object
    // has a simulated class: it changes the others by the fields the Inspector fills. Setup.Make makes it, after the
    // Tilemap2D scene, whose tile it uses: `run.mjs --setup`, then copy Assets/Scenes/Switches2D.unity and its .meta
    // back. Not in Build Settings: its test opens it by its path.
    public static class SwitchesSetup2D
    {
        const string ScenePath = "Assets/Scenes/Switches2D.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var tile = AssetDatabase.LoadAssetAtPath<Tile>("Assets/Tiles/Ground.asset");
            foreach (var (prefix, x) in new[] { ("", 0f), ("Unity", 40f) })
            {
                var made = new List<GameObject>();
                GameObject Made(string name, Transform parent, Vector3 at)
                {
                    var item = new GameObject(prefix + name);
                    if (parent != null) item.transform.SetParent(parent, false);
                    item.transform.localPosition = at;
                    made.Add(item);
                    return item;
                }

                Made("SwitchFloor", null, new Vector3(x + 8, -0.5f, 0)).AddComponent<BoxCollider2D>().size = new Vector2(30, 1);
                var wall = Made("SwitchWall", null, new Vector3(x, 2, 0));
                wall.AddComponent<BoxCollider2D>();
                var second = wall.AddComponent<PolygonCollider2D>();
                second.points = new[] { new Vector2(2, -0.5f), new Vector2(4, -0.5f), new Vector2(4, 1), new Vector2(3.6f, 1),
                                        new Vector2(3.6f, 0.5f), new Vector2(2.4f, 0.5f), new Vector2(2.4f, 1), new Vector2(2, 1) };
                var knob = Made("SwitchKnob", wall.transform, new Vector3(6, 0, 0)).AddComponent<BoxCollider2D>();
                var grid = Made("SwitchGrid", null, new Vector3(x + 9, 2, 0));
                grid.AddComponent<Grid>();
                var map = Made("SwitchTiles", grid.transform, Vector3.zero);
                var tilemap = map.AddComponent<Tilemap>();
                for (var i = -1; i < 2; i++) tilemap.SetTile(new Vector3Int(i, 0, 0), tile);
                var tiles = map.AddComponent<TilemapCollider2D>();
                tiles.enabled = false;
                var ledge = Made("SwitchLedge", null, new Vector3(x + 14, 2, 0));
                foreach (var along in new[] { 0f, 3f })
                {
                    var box = ledge.AddComponent<BoxCollider2D>();
                    box.size = new Vector2(2, 0.5f);
                    box.offset = new Vector2(along, 0);
                    box.usedByEffector = true;
                }
                var effector = ledge.AddComponent<PlatformEffector2D>();
                var over = new[] { 0f, 3f, 6f, 9.25f, 14f, 17f };
                for (var i = 0; i < over.Length; i++)
                {
                    var crate = Made("SwitchCrate" + i, null, new Vector3(x + over[i], 5, 0));
                    crate.AddComponent<BoxCollider2D>().size = new Vector2(0.5f, 0.5f);
                    crate.AddComponent<Rigidbody2D>();
                }
                var hung = Made("SwitchRope", null, new Vector3(x + 20, 6, 0));
                hung.AddComponent<CircleCollider2D>().radius = 0.25f;
                hung.AddComponent<Rigidbody2D>();
                var rope = hung.AddComponent<DistanceJoint2D>();
                rope.autoConfigureConnectedAnchor = false;
                rope.connectedAnchor = new Vector2(x + 20, 6.5f);
                rope.autoConfigureDistance = false;
                rope.distance = 2;
                rope.maxDistanceOnly = true;
                rope.enabled = false;
                if (prefix == "") hung.AddComponent<Catcher2D>();
                else hung.AddComponent<UnityCatcher2D>();
                var code = Made("Shutter", null, new Vector3(x, 0, 0));
                if (prefix == "")
                {
                    var shutter = code.AddComponent<Shutter2D>();
                    (shutter.wall, shutter.second, shutter.knob, shutter.tiles, shutter.ledge) = (wall, second, knob, tiles, effector);
                }
                else
                {
                    var shutter = code.AddComponent<UnityShutter2D>();
                    (shutter.wall, shutter.second, shutter.knob, shutter.tiles, shutter.ledge) = (wall, second, knob, tiles, effector);
                    foreach (var item in made) item.AddComponent<UnityOnlyPhysics>();
                }
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
