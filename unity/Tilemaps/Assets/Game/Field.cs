using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Tilemaps;

// A map the match changes, by commands
public class Field : SimulatedIdentity
{
    public Tilemap map;
    public TileBase[] tiles;
    public TileBase last;
    public int dug, mined, answers;
    public List<Vector2> asked = new List<Vector2>();
    public List<bool> solid = new List<bool>();
    public float within;

    [Command]
    public void Some(int seed, int count, [Sender] PlayerID sender = default) => Changes.Some(map, tiles, seed, count);

    [Command]
    public void Many([Sender] PlayerID sender = default) => Changes.Many(map, tiles);

    [Command]
    public void Clear([Sender] PlayerID sender = default) => map.ClearAllTiles();

    [Command]
    public void Put(Vector3Int cell, int tile, [Sender] PlayerID sender = default) => map.SetTile(cell, tiles[tile]);

    [Command]
    public void Dig(Vector3Int cell, [Sender] PlayerID sender = default)
    {
        last = map.GetTile(cell);
        if (last == null) return;
        dug++;
        map.SetTile(cell, null);
        if (last is OreTile ore)
        {
            mined += ore.hardness;
            map.SetTile(cell, ore.leaves);
        }
    }

    // Whether there's something at each point of `asked`, or `within` so far of it, once that's asked
    [Simulate]
    void Look()
    {
        if (asked.Count == 0) return;
        solid.Clear();
        foreach (var at in asked) solid.Add((within > 0 ? Physics2D.OverlapCircle(at, within) : Physics2D.OverlapPoint(at)) != null);
        asked.Clear();
        answers++;
    }

    [Command]
    public void Ask(Vector2 least, Vector2 most, int each, float by, [Sender] PlayerID sender = default)
    {
        within = by;
        for (int y = 0; y < each; y++)
            for (int x = 0; x < each; x++)
                asked.Add(least + new Vector2((most.x - least.x) * (x + 0.5f) / each, (most.y - least.y) * (y + 0.5f) / each));
    }
}
