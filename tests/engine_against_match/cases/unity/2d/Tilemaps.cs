// Tilemaps that simulated code reads and changes, under plain parents
using EngineAgainstMatch;
using UnityEngine;
using UnityEngine.Tilemaps;

public class Tilemaps2D : Cases2D
{
    protected override void Make()
    {
        foreach (var (name, at, turned, scale) in new[] {
            ("nothing", V(0, 0), 0, V(1, 1, 1)), ("moved", V(2, 1), 0, V(1, 1, 1)), ("turned", V(1, 0), 20, V(1, 1, 1)), ("scaled", V(1, 0), 0, V(2, 2, 2)), ("uneven", V(0, 0), 0, V(2, 0.5f, 1)), ("all", V(1, 2, 3), 10, V(1.5f, 1.5f, 1.5f)) })
        {
            foreach (var whole in new[] { false, true })
            {
                Scenario($"tilemaps/dug_{name}{(whole ? "_composite" : "")}", 2, $"A ball lies on a tilemap{(whole ? " merged by a composite" : "")}, under {(name == "nothing" ? "nothing" : $"a plain parent that is {name}")}, whose tile under it is dug out.", Place(0.15f, 3), Flag(1));
                GameObject above = null;
                if (name != "nothing")
                {
                    above = Thing("Level", at, V(0, 0, turned));
                    above.transform.localScale = scale;
                }
                var grid = Thing("Grid", V(0.5f, 0.25f), default, above);
                grid.AddComponent<Grid>();
                var tiles = Thing("Tiles", V(0, 0.25f), default, grid);
                var map = tiles.AddComponent<Tilemap>();
                var tile = Saved(ScriptableObject.CreateInstance<Tile>(), "Tile");
                tile.colliderType = Tile.ColliderType.Grid;
                UnityEditor.EditorUtility.SetDirty(tile);
                for (var x = -2; x < 4; x++) map.SetTile(new Vector3Int(x, -1, 0), tile);
                var its = tiles.AddComponent<TilemapCollider2D>();
                if (whole)
                {
                    its.compositeOperation = Collider2D.CompositeOperation.Merge;
                    tiles.AddComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Static;
                    tiles.AddComponent<CompositeCollider2D>().geometryType = CompositeCollider2D.GeometryType.Polygons;
                }
                var over = map.GetCellCenterWorld(new Vector3Int(1, -1, 0)) + tiles.transform.TransformVector(V(0, 0.5f)) + tiles.transform.up * 0.2f;
                var ball = Body(Ball("Ball", over, 0.15f));
                Watch(ball, "place");
                Watch(Script(Thing("Digger"), "Digger2D", "map", map, "grid", grid), "localAt at middle cell back there");
            }
        }
    }
}
