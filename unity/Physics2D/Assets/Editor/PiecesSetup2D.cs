using System.Collections.Generic;
using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Tilemaps;

namespace Yard2D.Editor
{
    // How the Pieces2D scene was made, through Unity's own API: the simulation's at x = 0 (Slider2D) and Unity's own at
    // x = 140 (UnitySlider2D, every object kept Unity's by UnityOnlyPhysics). Each is a box that can't turn against a collider
    // that is several shapes, each pair above and to the right of the one before, so that nothing falls on another:
    // PieceComb, one that slides along a polygon in the shape of a comb, from over one tooth to past the last; PieceEdge, the
    // same along an EdgeCollider2D of six segments; PieceTiles, at rest on five tiles of a Tilemap, which is turned off under
    // it; PieceZone, one that goes through the comb as a trigger; PieceOff and PiecePast, at rest on both feet of a U upside
    // down, which is turned off under the one and ignored by the other (Slider2D). Setup.Make makes it, after the Tilemap2D
    // scene, whose tile it uses: `run.mjs --setup`, then copy Assets/Scenes/Pieces2D.unity and its .meta back. Not in Build
    // Settings: its test opens it by its path.
    public static class PiecesSetup2D
    {
        const string ScenePath = "Assets/Scenes/Pieces2D.unity";

        static readonly Vector2[] Comb =
        {
            new Vector2(0, 0), new Vector2(0, -1), new Vector2(1, -1), new Vector2(1, -0.5f), new Vector2(3, -0.5f), new Vector2(3, -1),
            new Vector2(4, -1), new Vector2(4, -0.5f), new Vector2(7, -0.5f), new Vector2(7, -1), new Vector2(8, -1), new Vector2(8, 0)
        };

        static readonly Vector2[] Feet =
        {
            new Vector2(0, 0), new Vector2(0, -1), new Vector2(4, -1), new Vector2(4, 0), new Vector2(3, 0), new Vector2(3, -0.5f),
            new Vector2(1, -0.5f), new Vector2(1, 0)
        };

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var tile = AssetDatabase.LoadAssetAtPath<Tile>("Assets/Tiles/Ground.asset");
            foreach (var (prefix, left) in new[] { ("", 0f), ("Unity", 140f) })
            {
                Vector3 At(int row) => new Vector3(left + 12 * row, 10 * row, 0);
                var made = new List<GameObject>();
                GameObject Made(string name, Transform parent, Vector3 at)
                {
                    var item = new GameObject(prefix + name);
                    if (parent != null) item.transform.SetParent(parent, false);
                    item.transform.localPosition = at;
                    made.Add(item);
                    return item;
                }

                Collider2D Under(string name, int row, Vector2[] points)
                {
                    var polygon = Made(name + "Under", null, At(row)).AddComponent<PolygonCollider2D>();
                    polygon.points = points;
                    return polygon;
                }

                void Slider(string name, int row, Vector3 at, Vector2 size, float speed, Collider2D under, bool turnsOff = false, bool ignores = false)
                {
                    var item = Made(name, null, At(row) + at);
                    item.AddComponent<BoxCollider2D>().size = size;
                    item.AddComponent<Rigidbody2D>().freezeRotation = true;
                    if (prefix == "")
                    {
                        var slider = item.AddComponent<Slider2D>();
                        (slider.under, slider.speed, slider.turnsOff, slider.ignores) = (under, speed, turnsOff, ignores);
                    }
                    else
                    {
                        var slider = item.AddComponent<UnitySlider2D>();
                        (slider.under, slider.speed, slider.turnsOff, slider.ignores) = (under, speed, turnsOff, ignores);
                    }
                }

                var size = new Vector2(1.5f, 0.5f);
                Slider("PieceComb", 0, new Vector3(1, 0.26f, 0), size, 4, Under("PieceComb", 0, Comb));
                var edge = Made("PieceEdgeUnder", null, At(1)).AddComponent<EdgeCollider2D>();
                edge.points = new[] { new Vector2(0, 0), new Vector2(1, 0), new Vector2(2, 0), new Vector2(3, 0), new Vector2(4, 0), new Vector2(6, 0), new Vector2(8, 0) };
                Slider("PieceEdge", 1, new Vector3(1, 0.26f, 0), size, 4, edge);
                var grid = Made("PieceGrid", null, At(2));
                grid.AddComponent<Grid>();
                var map = Made("PieceTilesUnder", grid.transform, Vector3.zero);
                var tilemap = map.AddComponent<Tilemap>();
                for (var i = 0; i < 8; i++) tilemap.SetTile(new Vector3Int(i, -1, 0), tile);
                Slider("PieceTiles", 2, new Vector3(4, 0.26f, 0), new Vector2(3.6f, 0.5f), 0, map.AddComponent<TilemapCollider2D>(), turnsOff: true);
                var zone = Under("PieceZone", 3, Comb);
                zone.isTrigger = true;
                Slider("PieceZone", 3, new Vector3(-2, -0.25f, 0), size, 6, zone);
                GameObject.Find(prefix + "PieceZone").GetComponent<Rigidbody2D>().gravityScale = 0;
                Slider("PieceOff", 4, new Vector3(2, 0.26f, 0), new Vector2(3.6f, 0.5f), 0, Under("PieceOff", 4, Feet), turnsOff: true);
                Slider("PiecePast", 5, new Vector3(2, 0.26f, 0), new Vector2(3.6f, 0.5f), 0, Under("PiecePast", 5, Feet), ignores: true);
                if (prefix != "")
                    foreach (var item in made) item.AddComponent<UnityOnlyPhysics>();
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
