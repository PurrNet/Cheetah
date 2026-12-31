// Unity's Tilemap in simulated code: cells read and changed, which the match keeps (Lowerer.Unity.Tilemaps). Each of `asks` is
// one thing it's asked to do.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Tilemaps;

public partial class Digger : SimulatedIdentity
{
    public Tilemap map;
    public Tilemap extra; // One of Unity's own, which only a View names
    public Grid grid;
    public TileBase rubble;
    public Tile wall;
    public OreTile gold;
    public TileBase[] floors;
    public List<TileBase> found;
    public TileBase shownOnly;
    public BoundsInt room = new BoundsInt(0, 0, 0, 4, 3, 1);
    public int asks;
    public int power = 3;
    public int dug;
    public int score;
    public BoundsInt last;
    public Vector3 middle;
    public Vector3 corner;
    public GameObject minerPrefab;
    TileBase carried;

    [Simulate]
    void Tick()
    {
        if (map == null || grid == null)
            return;
        int asked = asks;
        asks = 0;
        var cell = map.WorldToCell(transform.position);
        if (asked == 1)
            Dig(cell);
        else if (asked == 2)
            Areas();
        else if (asked == 3)
            Looks(cell);
        else if (asked == 4)
            Places(cell);
        else if (asked == 5)
            Fills();
        else if (asked == 6)
            Instantiate(minerPrefab).GetComponent<Tilemap>().SetTile(Vector3Int.zero, gold);
    }

    void Dig(Vector3Int cell)
    {
        var tile = map.GetTile(cell);
        if (tile == null)
            return;
        dug += 1;
        map.SetTile(cell, null);
        map.SetTile(cell + Vector3Int.up, rubble);
        if (tile == rubble && tile != wall)
            score += 1;
        if (tile is OreTile ore && ore.Breaks(power))
        {
            score += ore.Worth + ore.hardness;
            map.SetTile(cell, ore.leaves);
        }
        var above = map.GetTile<OreTile>(cell + Vector3Int.up);
        if (above != null)
            score += 1000 * above.hardness;
        if (tile as OreTile)
            score += 100;
        if (tile is Tile)
            score += 200;
        if (tile is not OreTile)
            score += 400;
        carried = tile;
        if (carried is not null)
            found.Add(carried);
        if (tile.name == "Gold" && wall.colliderType == Tile.ColliderType.Grid)
            score += 2000;
        View(() => map.color = Color.Lerp(Color.white, Color.gray, dug / 100f));
        View(() => extra.SetTile(cell, shownOnly));
        View(() => Debug.Log(tile.name));
    }

    // Goes over cells, and moves a box's sides
    void Areas()
    {
        var bounds = map.cellBounds;
        foreach (var at in bounds.allPositionsWithin)
            if (map.HasTile(at))
                score += 1;
        for (int x = bounds.xMin; x < bounds.xMax; x++)
            for (int y = bounds.yMin; y < bounds.yMax; y++)
                if (map.GetTile(new Vector3Int(x, y)) == gold)
                    map.SetTile(new Vector3Int(x, y), floors[0]);
        var area = new BoundsInt(Vector3Int.zero, new Vector3Int(2, 2, 1));
        area.xMax = 5;
        area.min -= Vector3Int.one;
        area.position += Vector3Int.right;
        area.SetMinMax(area.min, area.max + Vector3Int.up);
        if (area.Contains(Vector3Int.zero) && area != room)
            last = area;
    }

    void Fills()
    {
        TileBase[] taken = map.GetTilesBlock(room);
        var beside = room;
        beside.x += 20;
        map.SetTilesBlock(beside, taken);
        map.BoxFill(new Vector3Int(-10, 10, 0), wall, -10, 10, -8, 12);
        map.FloodFill(new Vector3Int(-9, 11, 0), rubble);
        map.SwapTile(rubble, floors[1]);
        map.SetTiles(new[] { new Vector3Int(30, 0, 0), new Vector3Int(31, 0, 0) }, new TileBase[] { rubble, null });
        if (map.ContainsTile(rubble))
            score += map.GetUsedTilesCount();
        map.ClearAllTiles();
        map.CompressBounds();
        map.SetTile(Vector3Int.zero, floors[1]);
    }

    void Looks(Vector3Int cell)
    {
        map.SetTile(new TileChangeData(cell, wall, Color.red, Matrix4x4.identity), true);
        var change = new TileChangeData { position = cell + Vector3Int.right, tile = gold, color = Color.white, transform = Matrix4x4.Rotate(Quaternion.Euler(0, 0, 90)) };
        change.tile = wall;
        map.SetTile(change, false);
        map.SetTileFlags(cell, TileFlags.None);
        map.SetColor(cell, Color.Lerp(map.GetColor(cell), Color.black, 0.5f));
        map.SetTransformMatrix(cell, map.GetTransformMatrix(cell) * Matrix4x4.Scale(new Vector3(-1, 1, 1)));
        map.SetColliderType(cell, Tile.ColliderType.None);
        if ((map.GetTileFlags(cell) & TileFlags.LockColor) == 0 && !map.GetTileFlags(cell).HasFlag(TileFlags.LockTransform) && map.GetColliderType(cell) == Tile.ColliderType.None)
            score += 1;
        map.RefreshTile(cell + Vector3Int.right);
    }

    void Places(Vector3Int cell)
    {
        middle = map.GetCellCenterWorld(cell);
        corner = grid.CellToWorld(grid.WorldToCell(middle)) + grid.cellSize;
        transform.position = Vector3.Lerp(middle, corner, 0.5f);
    }
}
