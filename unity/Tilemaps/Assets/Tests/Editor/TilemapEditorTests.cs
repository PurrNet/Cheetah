// What the editor exports of a Tilemap for the match, held against Unity's own TilemapCollider2D, what's said of one, and the
// builds that follow what's changed of it

using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.TestTools;
using UnityEngine.Tilemaps;
using Directory = System.IO.Directory;
using File = System.IO.File;
using Path = System.IO.Path;

public class TilemapEditorTests
{
    const string Scene = "Assets/Scenes/Tilemaps.unity", Folder = "Temp/Tilemaps";

    static TileBase Tile(string name) => AssetDatabase.LoadAssetAtPath<TileBase>($"Assets/Tiles/{name}.asset");

    static void Builds() => Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));

    // ---- What an export says is solid ----

    // How a cell lies and collides
    sealed class Look
    {
        public int collider;
        public float[] turn = { 1, 0, 0, 1, 0, 0, 0 };
        public List<Vector2[]> pieces = new List<Vector2[]>();

        public void Read(string[] words)
        {
            if (words[0] == "collider") collider = int.Parse(words[1]);
            if (words[0] == "turn") turn = Numbers(words, 1);
            if (words[0] == "piece") pieces.Add(Points(words, 2));
        }
    }

    // A tile as it is alone, and by which of its neighbors are the same
    sealed class Exported
    {
        public Look alone = new Look();
        public List<Look> looks = new List<Look>();
        public int[] around;
        public bool drawn;

        public Exported(string file)
        {
            var look = alone;
            foreach (var words in File.ReadLines(file).Select(line => line.Split(' ')))
            {
                if (words[0] == "look") looks.Add(look = new Look());
                if (words[0] == "drawn") drawn = words[1] == "1";
                if (words[0] == "around") around = words.Skip(1).Select(int.Parse).ToArray();
                look.Read(words);
            }
        }
    }

    static float[] Numbers(string[] words, int from) => words.Skip(from).Select(v => float.Parse(v, CultureInfo.InvariantCulture)).ToArray();

    static Vector2[] Points(string[] words, int from)
    {
        var numbers = Numbers(words, from);
        return Enumerable.Range(0, numbers.Length / 2).Select(i => new Vector2(numbers[2 * i], numbers[2 * i + 1])).ToArray();
    }

    // The pieces of every cell of a map, on the map's own plane, as packages/tiles puts them
    static List<Vector2[]> Pieces(string text, Tilemap map)
    {
        float[] steps = null, anchor = null, aside = { 0, 0 };
        var outline = new Vector2[0];
        var axes = new[] { 0, 1, 2 };
        var depth = 0f;
        var tiles = new List<Exported>();
        var kinds = new List<(int tile, int own, Look look)>();
        var all = new List<Vector2[]>();
        foreach (var words in text.Split('\n').Select(line => line.Split(' ')))
        {
            switch (words[0])
            {
                case "layout": steps = Numbers(words, 1); break;
                case "outline": outline = Points(words, 2); break;
                case "aside": aside = Numbers(words, 1); break;
                case "anchor": anchor = Numbers(words, 1); break;
                case "depth": depth = Numbers(words, 1)[0]; break;
                case "axes": axes = words.Skip(1).Select(int.Parse).ToArray(); break;
                case "tile": tiles.Add(new Exported(Path.Combine(Folder, words[1] + "_" + words[2] + ".tile"))); break;
                case "kind": kinds.Add((int.Parse(words[1]), int.Parse(words[2]), new Look())); break;
                case "chunk":
                    var at = new Vector3Int(int.Parse(words[1]), int.Parse(words[2]), int.Parse(words[3]));
                    for (var i = 0; i < 256; i++)
                    {
                        var kind = int.Parse(words[4 + i]);
                        if (kind > 0) Cell(new Vector3Int(at.x * 16 + i % 16, at.y * 16 + i / 16, at.z), kinds[kind - 1]);
                    }
                    break;
                default: if (kinds.Count > 0) kinds[kinds.Count - 1].look.Read(words); break;
            }
        }
        return all;

        void Cell(Vector3Int cell, (int tile, int own, Look look) kind)
        {
            var tile = tiles[kind.tile];
            var seen = tile.alone;
            var odd = (cell.y & 1) != 0;
            if (tile.around != null)
            {
                var (same, n) = (0, 0);
                for (var y = -1; y <= 1; y++)
                    for (var x = -1; x <= 1; x++)
                    {
                        if (x == 0 && y == 0) continue;
                        if (map.GetTile(cell + new Vector3Int(x, y, 0)) == map.GetTile(cell)) same |= 1 << n;
                        n++;
                    }
                seen = tile.looks[tile.around[tile.around.Length > 256 && odd ? 256 + same : same]];
            }
            var collider = (kind.own & 2) != 0 ? kind.look.collider : seen.collider;
            var pieces = (kind.own & 1) != 0 ? kind.look.pieces : seen.pieces;
            var turn = (kind.own & 4) != 0 ? kind.look.turn : seen.turn;
            var place = new[] { steps[0] * cell.x + steps[2] * cell.y + steps[4] * cell.z, steps[1] * cell.x + steps[3] * cell.y + steps[5] * cell.z, depth * cell.z };
            if (odd) (place[0], place[1]) = (place[0] + steps[6], place[1] + steps[7]);
            if ((cell.x & 1) != 0) (place[0], place[1]) = (place[0] + steps[8], place[1] + steps[9]);
            var about = new Vector2(anchor[0], anchor[1]);
            var from = new Vector2(place[axes[0]], place[axes[1]]) + about;
            if (collider == 2 && axes[2] == 2) pieces = new List<Vector2[]> { outline.Select(p => p + new Vector2(aside[0], aside[1]) - about).ToArray() };
            else if (collider != 1) return;
            if (collider == 2 && !tile.drawn && (kind.own & 1) == 0) turn = new float[] { 1, 0, 0, 1, 0, 0, 0 };
            foreach (var piece in pieces)
                all.Add(piece.Select(p => from + new Vector2(turn[0] * p.x + turn[2] * p.y + turn[4], turn[1] * p.x + turn[3] * p.y + turn[5])).ToArray());
        }
    }

    // The same of Unity's own collider
    static List<Vector2[]> Unitys(TilemapCollider2D collider)
    {
        collider.ProcessTilemapChanges();
        var group = new PhysicsShapeGroup2D();
        if (collider.shapeCount > 0) collider.GetShapes(group);
        var back = collider.transform.worldToLocalMatrix * group.localToWorldMatrix;
        return Enumerable.Range(0, group.shapeCount).Select(i => Enumerable.Range(0, group.GetShape(i).vertexCount).Select(k => (Vector2)back.MultiplyPoint3x4(group.GetShapeVertex(i, k))).ToArray()).ToList();
    }

    static bool Solid(List<Vector2[]> pieces, Vector2 at) => pieces.Any(piece =>
    {
        var (left, right) = (false, false);
        for (var i = 0; i < piece.Length; i++)
        {
            var (a, b) = (piece[i], piece[(i + 1) % piece.Length]);
            var side = (b.x - a.x) * (at.y - a.y) - (b.y - a.y) * (at.x - a.x);
            left |= side > 0;
            right |= side < 0;
        }
        return left != right;
    });

    static float FromAnEdge(List<Vector2[]> pieces, Vector2 at) => pieces.Count == 0 ? float.MaxValue : pieces.Min(piece => Enumerable.Range(0, piece.Length).Min(i =>
    {
        var (a, b) = (piece[i], piece[(i + 1) % piece.Length]);
        var along = Mathf.Clamp01(Vector2.Dot(at - a, b - a) / Mathf.Max((b - a).sqrMagnitude, 1e-12f));
        return (a + (b - a) * along - at).magnitude;
    }));

    // On every kind of Grid, with a gap between its cells and none, and tiles turned, flipped, whole and by their sprites
    [Test]
    public void EveryGridIsSolidWhereUnitysIs()
    {
        if (Directory.Exists(Folder)) Directory.Delete(Folder, true);
        Directory.CreateDirectory(Folder);
        var tiles = new[] { "Block", "Slope", "Red", "Gold", "Fence", "Air", "Unseen" }.Select(Tile).ToArray();
        var random = new System.Random(5);
        var wrong = new List<string>();
        foreach (GridLayout.CellLayout layout in Enum.GetValues(typeof(GridLayout.CellLayout)))
            foreach (GridLayout.CellSwizzle swizzle in Enum.GetValues(typeof(GridLayout.CellSwizzle)))
                foreach (var gap in new[] { Vector3.zero, new Vector3(0.1f, 0.2f, 0.05f) })
                {
                    var grid = new GameObject("Grid").AddComponent<Grid>();
                    grid.cellLayout = layout;
                    grid.cellSwizzle = swizzle;
                    grid.cellSize = new Vector3(1.2f, 0.9f, 0.5f);
                    if (gap != Vector3.zero) grid.cellGap = gap;
                    var map = new GameObject("Map").AddComponent<Tilemap>();
                    map.transform.SetParent(grid.transform, false);
                    map.tileAnchor = new Vector3(0.5f, 0.3f, 0.25f);
                    var collider = map.gameObject.AddComponent<TilemapCollider2D>();
                    for (var i = 0; i < 60; i++)
                    {
                        var cell = new Vector3Int(random.Next(-9, 9), random.Next(-9, 9), random.Next(4) == 0 ? 1 : 0);
                        map.SetTile(cell, tiles[random.Next(tiles.Length)]);
                        if (random.Next(4) == 0) map.SetTransformMatrix(cell, Matrix4x4.TRS(new Vector3(0.2f, 0, 0), Quaternion.Euler(0, 0, 90 * random.Next(4)), new Vector3(random.Next(2) * 2 - 1, 1, 1)));
                    }
                    map.RefreshAllTiles();
                    var exported = 0;
                    var its = Pieces(PurrTiles.Text(map, Folder, "", ref exported), map);
                    var unitys = Unitys(collider);
                    var (differ, solid) = (0, 0);
                    for (var i = 0; i < 1500; i++)
                    {
                        var at = new Vector2((float)random.NextDouble() * 26 - 13, (float)random.NextDouble() * 22 - 11);
                        var is_ = Solid(unitys, at);
                        solid += is_ ? 1 : 0;
                        if (Solid(its, at) != is_ && Mathf.Min(FromAnEdge(its, at), FromAnEdge(unitys, at)) > 0.002f) differ++;
                    }
                    if (differ > 0) wrong.Add($"{layout}, {swizzle}, gap {gap}: {differ} of 1500 points ({solid} solid) aren't as Unity's");
                    UnityEngine.Object.DestroyImmediate(grid.gameObject);
                }
        PurrTiles.Done();
        CollectionAssert.IsEmpty(wrong);
    }

    // A tile that's no asset can't be put anywhere by the match's code, or shown by another player's
    [Test]
    public void ATileThatsNoAssetIsSaid()
    {
        Directory.CreateDirectory(Folder);
        var grid = new GameObject("Grid", typeof(Grid));
        try
        {
            var map = new GameObject("Homemade").AddComponent<Tilemap>();
            map.transform.SetParent(grid.transform, false);
            map.SetTile(Vector3Int.zero, ScriptableObject.CreateInstance<Tile>());
            LogAssert.Expect(LogType.Warning, new Regex("Homemade"));
            var exported = 0;
            PurrTiles.Text(map, Folder, "Assets/Some.unity", ref exported);
        }
        finally
        {
            PurrTiles.Done();
            UnityEngine.Object.DestroyImmediate(grid);
        }
    }

    // ---- What's said of one ----

    [Test]
    public void TheInspectorSaysItsTheMatchs()
    {
        Builds();
        Assert.IsTrue(PurrObjectHints.Load(120), "purr answers what the bake does with each kind of component");
        EditorSceneManager.OpenScene(Scene, OpenSceneMode.Single);
        var hint = PurrObjectHints.Of(GameObject.Find("Ground"));
        StringAssert.Contains("its Tilemap", hint.entityLine);
        CollectionAssert.Contains(hint.rows.Select(r => r.Line).ToList(), "Tilemap (Simulated): its tiles are the match's, and simulated code can change them");
        CollectionAssert.Contains(PurrObjectHints.Of(GameObject.Find("Ground's grid")).rows.Select(r => r.Line).ToList(), "Grid (Simulated): simulated code can ask where its cells are");
    }

    // ---- Builds ----

    // A tile painted in a scene, and a tile asset that's changed, are the match's once the game is built again, which both owe it
    [UnityTest]
    public IEnumerator AChangedTileOwesABuild()
    {
        Builds();
        Assert.IsFalse(PurrBuild.Stale(), "nothing changed since");
        var had = File.ReadAllText(Scene);
        var block = (Tile)Tile("Block");
        var builds = PurrSettings.instance.buildWhileEditing;
        PurrSettings.instance.buildWhileEditing = false; // (or a slow frame starts the build it owes before it's asked)
        try
        {
            var scene = EditorSceneManager.OpenScene(Scene, OpenSceneMode.Single);
            GameObject.Find("Ground").GetComponent<Tilemap>().SetTile(new Vector3Int(0, 3, 0), block);
            EditorSceneManager.MarkSceneDirty(scene);
            Assert.IsTrue(EditorSceneManager.SaveScene(scene));
            yield return null;
            Assert.IsTrue(PurrBuild.Stale(), "a tile was painted");
            Builds();
            Assert.IsFalse(PurrBuild.Stale(), "the build has it");
            block.colliderType = UnityEngine.Tilemaps.Tile.ColliderType.None;
            EditorUtility.SetDirty(block);
            AssetDatabase.SaveAssets();
            yield return null;
            Assert.IsTrue(PurrBuild.Stale(), "the tile has no collider now");
            Builds();
            Assert.IsFalse(PurrBuild.Stale(), "the build has that too");
        }
        finally
        {
            PurrSettings.instance.buildWhileEditing = builds;
            block.colliderType = UnityEngine.Tilemaps.Tile.ColliderType.Grid;
            EditorUtility.SetDirty(block);
            AssetDatabase.SaveAssets();
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            File.WriteAllText(Scene, had);
            AssetDatabase.Refresh();
        }
        Builds();
    }
}
