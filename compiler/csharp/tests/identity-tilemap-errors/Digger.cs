// Unity's Tilemap in simulated code. A View changes a tile's picture alone, and the match keeps the colliders the build has,
// so a line that sets tiles is told so with what to do, and one that only colors them isn't.

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Tilemaps;

public partial class Digger : SimulatedIdentity
{
    public Tilemap map;
    public TileBase tile;
    public int dug;

    [Simulate]
    void Tick()
    {
        dug += 1;
        map.SetTile(new Vector3Int(dug, 0, 0), null); // expect: PCS0548
        map.ClearAllTiles(); // expect: PCS0548
        map.SetColor(new Vector3Int(dug, 0, 0), Color.red); // expect: PCS0548
        View(() => map.SetTile(new Vector3Int(dug, 0, 0), tile));
    }
}
