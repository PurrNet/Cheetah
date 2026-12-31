// The other ways to a Tilemap: the object's own, one handed to a method, one looked for and one an object is given; and the other
// ways to ask what a tile is.

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Tilemaps;

[RequireComponent(typeof(Tilemap))]
public class Miner : SimulatedIdentity
{
    public TileBase tile;
    public TileBase spare;
    public Digger digger;
    public OreTile ore;
    public OreTile[] ores;
    public int count;
    public int found;
    public int kind;
    public int ticks;
    public Tilemap other;
    Tilemap ground;

    void Awake() => ground = GetComponent<Tilemap>();

    [On<Events.Spawned>]
    void Finds()
    {
        foreach (var each in FindObjectsByType<Tilemap>(FindObjectsSortMode.None))
            if (each != ground)
                other = each;
        if (TryGetComponent(out Tilemap mine) && mine.HasTile(Vector3Int.zero)) // expect: PCS0901
            found += 1;
    }

    [Simulate]
    void Tick()
    {
        ticks += 1;
        if (ticks > 1)
            return;
        kind = Kind(ground.GetTile(Vector3Int.zero)) * 10 + Kind(tile);
        ground.SetTile(Vector3Int.right, tile);
        if (other != null && other != ground)
            other.SetTile(Vector3Int.zero, null);
        if (digger != null && digger.map != null)
            Fills(digger.map, Vector3Int.one);
        foreach (var each in ores)
            if (ground.ContainsTile(each) && each.hardness == 2)
                count += Worth(each);
        ore = ground.GetTile<OreTile>(Vector3Int.zero);
        count += (ground.GetTile(Vector3Int.right) as OreTile)?.hardness ?? 100;
        count += ore?.hardness ?? -1;
        spare ??= ore;
        ground.SetTile(Vector3Int.up, ground.GetTile(Vector3Int.up) ?? spare);
        if (spare is OreTile { hardness: 2 } && tile is { name: "Wall" } && ore is not null)
            count += 1000;
        TileFlags flags = TileFlags.LockColor | TileFlags.LockTransform;
        flags &= ~TileFlags.LockColor;
        ground.SetTileFlags(Vector3Int.right, flags);
        Rect2(ground.cellBounds);
    }

    void Fills(Tilemap map, Vector3Int at)
    {
        for (int i = 0; i < 3; i++)
            map.SetTile(at + new Vector3Int(i, 0, 0), i == 1 ? tile : null);
    }

    static int Kind(TileBase tile)
    {
        switch (tile)
        {
            case OreTile ore when ore.hardness < 3:
                return 3;
            case OreTile:
                return 2;
            case null:
                return 0;
            default:
                return 1;
        }
    }

    static int Worth(OreTile ore) => ore.Worth;

    void Rect2(BoundsInt area)
    {
        found += 10 * (area.size.x * area.size.y + area.x + area.zMax);
        area.ClampToBounds(new BoundsInt(0, 0, 0, 1, 1, 1));
        if (area != default && !area.Equals(ground.cellBounds))
            found += 1000 * area.size.x;
    }

    [View]
    void Draw()
    {
        if (digger != null && digger.map.GetTile(Vector3Int.zero) == tile)
            digger.map.color = Color.red;
        ground.color = Color.green;
    }
}

public static class Weather
{
    [Simulate]
    static void Rains(Tilemap map, Miner miner)
    {
        if (map.HasTile(Vector3Int.zero))
            map.SetTile(Vector3Int.zero, miner.tile);
    }
}
