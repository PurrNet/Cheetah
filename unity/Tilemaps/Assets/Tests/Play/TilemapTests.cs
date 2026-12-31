#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using UnityEngine.Tilemaps;
using Object = UnityEngine.Object;

// Tiles the match's code changes, beside the same changes plain C# makes to a map of Unity's: what each shows, and what's solid
public class TilemapTests
{
    static readonly string[] Fields = { "Rectangle", "Hexagon", "Isometric", "Merged", "Outlined" };

    static IEnumerator Until(Func<bool> so, string what)
    {
        for (var until = Time.realtimeSinceStartup + 60; !so();)
        {
            if (Time.realtimeSinceStartup > until) Assert.Fail("waited for " + what + ": " + PurrRunner.current?.message);
            yield return null;
        }
    }

    // It's at a height and stays there, which what falls past it doesn't
    static IEnumerator Rests(Transform item, float y, string what)
    {
        var since = -1f;
        yield return Until(() =>
        {
            if (Mathf.Abs(item.position.y - y) > 0.02f) since = -1;
            else if (since < 0) since = Time.time;
            return since >= 0 && Time.time - since > 0.3f;
        }, what);
    }

    static IEnumerator Plays()
    {
        if (PurrRunner.current != null) Object.DestroyImmediate(PurrRunner.current.gameObject);
        yield return EditorSceneManager.LoadSceneAsyncInPlayMode("Assets/Scenes/Tilemaps.unity", new LoadSceneParameters(LoadSceneMode.Single));
        yield return Until(() => PurrRunner.current != null && PurrRunner.current.running && Shown(Named("Ground")), "the match");
    }

    static bool Shown(Component item) => item.TryGetComponent<PurrEntity>(out var view) && view.showing;
    static Field Named(string name) => GameObject.Find(name).GetComponent<Field>();
    static Tilemap Unitys(string name) => GameObject.Find("Unity's " + name).GetComponent<Tilemap>();
    static TileBase Tile(string name) => AssetDatabase.LoadAssetAtPath<TileBase>($"Assets/Tiles/{name}.asset");

    // A field's own, in order (Assets/Editor/Setup.cs)
    static TileBase[] All() => new[] { "Block", "Slope", "Red", "Gold", "Fence", "Air" }.Select(Tile).ToArray();

    static string Cell(Tilemap map, Vector3Int cell)
    {
        var tile = map.GetTile(cell);
        if (tile == null) return "none";
        var sprite = map.GetSprite(cell);
        return $"{tile.name}, sprite {(sprite == null ? "none" : sprite.name)}, color {map.GetColor(cell)}, flags {map.GetTileFlags(cell)}, collider {map.GetColliderType(cell)}, "
            + Regex.Replace(map.GetTransformMatrix(cell).ToString("0.###").Replace("\n", " ").Replace("\t", " "), @"-0(?![.\d])", "0"); // (Unity 7 says which 0 is less than 0)
    }

    // Every cell of the one is as the other's
    static List<string> Differ(Tilemap map, Tilemap unitys)
    {
        var said = new List<string>();
        foreach (var cell in new BoundsInt(-24, -10, 0, 50, 20, 1).allPositionsWithin)
        {
            var (its, theirs) = (Cell(map, cell), Cell(unitys, cell));
            if (its != theirs) said.Add($"{map.name} {cell}: {its}\n    not {theirs}");
        }
        return said;
    }

    // What's solid of the match's, asked by its own code, and of Unity's, 60 meters down
    static IEnumerator Solid(Field field, Tilemap unitys, string when)
    {
        const int each = 60;
        var middle = field.map.transform.position;
        Vector2 least = middle + new Vector3(-24, -14), most = middle + new Vector3(24, 14);
        var answers = field.answers;
        // (outlines have nothing inside them: those are met by a circle)
        var composite = unitys.GetComponent<CompositeCollider2D>();
        var within = composite != null && composite.geometryType == CompositeCollider2D.GeometryType.Outlines ? 0.2f : 0;
        field.Ask(least, most, each, within);
        yield return Until(() => field.answers > answers, field.name + " to be asked");
        Assert.AreEqual(each * each, field.solid.Count);
        var collider = composite != null ? (Collider2D)composite : unitys.GetComponent<TilemapCollider2D>();
        unitys.GetComponent<TilemapCollider2D>().ProcessTilemapChanges();
        Physics2D.SyncTransforms();
        bool met(Vector2 point, float by) => by > 0 ? Physics2D.OverlapCircleAll(point + Vector2.down * 60, by).Contains(collider) : collider.OverlapPoint(point + Vector2.down * 60);
        var (solid, wrong, where) = (0, 0, new SortedDictionary<string, int>());
        for (var i = 0; i < each * each; i++)
        {
            var at = least + new Vector2((most.x - least.x) * (i % each + 0.5f) / each, (most.y - least.y) * (i / each + 0.5f) / each);
            var theirs = met(at, within);
            if (theirs) solid++;
            if (theirs == field.solid[i]) continue;
            // Near an edge the two may differ by their own margins: the match's merged tiles are solid from a sixteenth of a cell in (InsetOf, tiles/colliders.purr), and that is √2 as far to the side of a slope
            var (inside, near) = (0, composite != null ? 0.09f : 0.02f);
            foreach (var by in new[] { Vector2.left, Vector2.right, Vector2.up, Vector2.down }) inside += collider.OverlapPoint(at + by * near + Vector2.down * 60) ? 1 : 0;
            if (within > 0 ? met(at, within - near) != met(at, within + near) : inside is not (0 or 4)) continue;
            var from = (collider.ClosestPoint(at + Vector2.down * 60) - at - Vector2.down * 60).magnitude;
            if (!theirs && from < within + near) continue; // (beside the tip of a slope, which none of the four is in)
            wrong++;
            var cell = field.map.WorldToCell(at);
            var what = $"{cell}, {(theirs ? "solid" : "empty")} in Unity: {Cell(unitys, cell)}\n    at {at.x:0.####}, {at.y:0.####}, {from:0.####} from the nearest that's solid; beside it "
                + string.Join("; ", new[] { Vector3Int.left, Vector3Int.right, Vector3Int.up, Vector3Int.down }.Select(by => Cell(unitys, cell + by)));
            where[what] = where.TryGetValue(what, out var had) ? had + 1 : 1;
        }
        Debug.Log($"[measured] {field.name} {when}: {solid} of {each * each} points solid, {wrong} of the match's not as Unity's");
        Assert.AreEqual(0, wrong, $"{field.name} {when}: points not as Unity's, by their cells:\n" + string.Join("\n", where.Take(8).Select(one => $"{one.Value} in {one.Key}")));
        if (when != "cleared") Assert.Greater(solid, 20, field.name);
    }

    // Random changes, many at once, and a map emptied: each map shows what Unity's does of the same calls, and is solid where it is
    [UnityTest]
    public IEnumerator TilesChangedInTheMatchAreAsUnitys()
    {
        yield return Plays();
        foreach (var name in Fields)
        {
            var (field, unitys) = (Named(name), Unitys(name));
            CollectionAssert.IsEmpty(Differ(field.map, unitys), "as the scene has them");
            yield return Solid(field, unitys, "as the scene has it");
            for (var round = 1; round <= 3; round++)
            {
                field.Some(round * 77, 60);
                Changes.Some(unitys, All(), round * 77, 60);
                yield return Until(() => Differ(field.map, unitys).Count == 0 || Waited(ref wait), $"{name} to show the changes");
                wait = 0;
                CollectionAssert.IsEmpty(Differ(field.map, unitys).Take(5), $"round {round}");
                yield return Solid(field, unitys, $"after round {round}");
            }
            field.Many();
            Changes.Many(unitys, All());
            yield return Until(() => Differ(field.map, unitys).Count == 0 || Waited(ref wait), $"{name} to show many");
            wait = 0;
            CollectionAssert.IsEmpty(Differ(field.map, unitys).Take(5), "many at once");
            yield return Solid(field, unitys, "after many at once");
            field.Clear();
            unitys.ClearAllTiles();
            yield return Until(() => Differ(field.map, unitys).Count == 0 || Waited(ref wait), $"{name} to be emptied");
            wait = 0;
            CollectionAssert.IsEmpty(Differ(field.map, unitys).Take(5), "emptied");
            yield return Solid(field, unitys, "cleared");
        }
    }

    static float wait;

    // Whether it's been five seconds, for a comparison to say what still differs rather than that it waited
    static bool Waited(ref float since)
    {
        if (since == 0) since = Time.realtimeSinceStartup;
        return Time.realtimeSinceStartup - since > 5;
    }

    // What stood on a tile falls as it's dug, and stands on one that's built; and plain C# reads which tile it was
    [UnityTest]
    public IEnumerator WhatStoodOnATileFalls()
    {
        yield return Plays();
        var ground = Named("Ground");
        var crate = GameObject.Find("Crate").transform;
        yield return Rests(crate, 60.45f, "the crate to stand on the ground");
        ground.Dig(new Vector3Int(0, -1, 0));
        yield return Rests(crate, 59.45f, "the crate to stand a tile down");
        Assert.IsNull(ground.map.GetTile(new Vector3Int(0, -1, 0)));
        Assert.AreSame(Tile("Block"), ground.last);
        Assert.AreEqual(1, ground.dug);
        ground.Dig(new Vector3Int(4, -1, 0));
        yield return Until(() => ground.dug == 2, "the gold to be dug");
        Assert.AreSame(Tile("Gold"), ground.last);
        Assert.AreEqual(5, ground.mined);
        yield return Until(() => ground.map.GetTile(new Vector3Int(4, -1, 0)) == Tile("Slope"), "what it leaves to be shown");
        ground.Dig(new Vector3Int(0, -2, 0));
        yield return Until(() => crate.position.y < 50, "the crate to fall through");
    }

    // A match that ends leaves the map as it last had it, as it leaves the objects, and says nothing of who changes it then.
    // The next one in the same scene starts from the scene's own tiles
    [UnityTest]
    public IEnumerator TheNextMatchHasTheScenesOwnTiles()
    {
        yield return Plays();
        var (field, unitys) = (Named("Rectangle"), Unitys("Rectangle"));
        field.Some(5, 100);
        yield return Until(() => Differ(field.map, unitys).Count > 20, "the changes");
        var runner = PurrRunner.current;
        var changed = Differ(field.map, unitys);
        runner.enabled = false;
        yield return null;
        CollectionAssert.AreEqual(changed, Differ(field.map, unitys), "with the match over");
        field.map.SetTile(new Vector3Int(30, 30, 0), Tile("Block"));
        LogAssert.NoUnexpectedReceived();
        runner.enabled = true;
        yield return Until(() => runner.running && Shown(field) && Differ(field.map, unitys).Count < 20, "the next match");
        CollectionAssert.IsEmpty(Differ(field.map, unitys).Take(5), "in the next match");
        field.Some(6, 40);
        Changes.Some(unitys, All(), 6, 40);
        yield return Until(() => Differ(field.map, unitys).Count == 0 || Waited(ref wait), "its changes");
        wait = 0;
        CollectionAssert.IsEmpty(Differ(field.map, unitys).Take(5), "as the next match has them");
    }

    // A body's own tiles go with it, and one that's made again has all of them
    [UnityTest]
    public IEnumerator ARaftOfTiles()
    {
        yield return Plays();
        var dock = GameObject.Find("Dock").GetComponent<Dock>();
        for (var round = 0; round < 2; round++)
        {
            dock.Launch(new Vector2(-3, 61.5f));
            yield return Until(() => Object.FindAnyObjectByType<Raft>() != null, "the raft");
            var raft = Object.FindAnyObjectByType<Raft>();
            Assert.AreEqual(8, Tiles(raft.map), $"round {round}: as the prefab has it");
            yield return Rests(raft.transform, 61, "the raft to stand on the ground");
            for (var x = -2; x < 2; x++) raft.Dig(new Vector3Int(x, -1, 0));
            yield return Rests(raft.transform, 60, "the raft to stand on what's left of it");
            Assert.AreEqual(4, Tiles(raft.map));
            raft.Sink();
            yield return Until(() => raft == null || !raft.gameObject.activeInHierarchy, "the raft to be gone");
        }
    }

    static int Tiles(Tilemap map)
    {
        var count = 0;
        foreach (var cell in new BoundsInt(-4, -4, 0, 8, 8, 1).allPositionsWithin) count += map.HasTile(cell) ? 1 : 0;
        return count;
    }

    // Tiles plain C# changes aren't what the match collides with, which it says
    [UnityTest]
    public IEnumerator PlainCodeIsTold()
    {
        yield return Plays();
        var ground = Named("Ground");
        ground.Dig(new Vector3Int(-3, -1, 0));
        yield return Until(() => !ground.map.HasTile(new Vector3Int(-3, -1, 0)), "the ground to be dug");
        LogAssert.NoUnexpectedReceived();
        LogAssert.Expect(LogType.Warning, new Regex("Ground's tiles were changed outside simulated code, so the match collides with the tiles it had"));
        ground.map.SetTile(new Vector3Int(-4, -1, 0), null);
        ground.map.SetTile(new Vector3Int(-5, -1, 0), null); // (said once)
        yield return null;
        LogAssert.NoUnexpectedReceived();
    }
}
#endif
