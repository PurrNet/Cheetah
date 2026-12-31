using UnityEngine;
using UnityEngine.Tilemaps;

// What's done to a map: by the match's code to one of the match's, and by the tests to one of Unity's beside it
public static class Changes
{
    static int Next(ref int seed, int most)
    {
        seed = (seed * 1103515245 + 12345) & 0x7fffffff;
        return (seed >> 8) % most;
    }

    // One of `tiles` put or taken in `count` cells, and some of them colored, turned, or without a collider
    public static void Some(Tilemap map, TileBase[] tiles, int seed, int count)
    {
        for (int i = 0; i < count; i++)
        {
            var cell = new Vector3Int(Next(ref seed, 24) - 12, Next(ref seed, 16) - 8, 0);
            int what = Next(ref seed, 10);
            if (what < 6)
                map.SetTile(cell, tiles[Next(ref seed, tiles.Length)]);
            else if (what == 6)
                map.SetTile(cell, null);
            else if (what == 7)
                map.SetColor(cell, new Color(Next(ref seed, 4) / 4f, 1, 0.5f, 1));
            else if (what == 8)
                map.SetTransformMatrix(cell, Matrix4x4.TRS(new Vector3(0.125f, 0, 0), Quaternion.Euler(0, 0, 90 * Next(ref seed, 4)), new Vector3(Next(ref seed, 2) * 2 - 1, 1, 1)));
            else if (map.HasTile(cell))
                map.SetColliderType(cell, Tile.ColliderType.None);
        }
    }

    // Many at once
    public static void Many(Tilemap map, TileBase[] tiles)
    {
        map.BoxFill(new Vector3Int(13, 0, 0), tiles[0], 13, 0, 16, 3);
        map.SwapTile(tiles[0], tiles[1]);
        map.SetTilesBlock(new BoundsInt(-20, 0, 0, 2, 2, 1), new TileBase[] { tiles[0], tiles[1], null, tiles[2] });
        map.SetTiles(new[] { new Vector3Int(20, 1, 0), new Vector3Int(21, 1, 0) }, new TileBase[] { tiles[2], tiles[0] });
        map.FloodFill(new Vector3Int(13, 0, 0), tiles[2]);
    }
}
