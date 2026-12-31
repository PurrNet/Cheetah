// What a Tilemap can't be asked in simulated code, each with what to write instead; and what a View may do to one of the match's.

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Tilemaps;

public partial class Digger : SimulatedIdentity
{
    public Tilemap map;
    public TileBase tile;
    public Tile wall;
    public Gem gem;
    public BoundsInt room;
    public int dug;

    [Simulate]
    void Tick()
    {
        dug += 1;
        map.SetTile(new Vector3Int(dug, 0, 0), null);
        map.color = Color.red; // expect: PCS0533
        var sprite = map.GetSprite(Vector3Int.zero); // expect: PCS0548
        map.InsertCells(Vector3Int.zero, Vector3Int.right); // expect: PCS0533
        dug += map.GetTilesRangeCount(Vector3Int.zero, Vector3Int.one); // expect: PCS0533
        var cell = map.layoutGrid.WorldToCell(transform.position); // expect: PCS0533
        wall.color = Color.red; // expect: PCS0564
        wall.sprite = null; // expect: PCS0541
        var made = ScriptableObject.CreateInstance<Tile>(); // expect: PCS0560
        dug = room.xMax = 4;
        room.xMax += 4;
        dug += gem.worth;
        bool isWall = tile is not Tile found;
        map.enabled = false; // expect: PCS0533
    }

    [Simulate]
    void Shows()
    {
        View(() => map.color = Color.red);
        View(() => map.SetTile(new Vector3Int(dug, 0, 0), tile)); // expect: PCS0553
        View(() => map.size = Vector3Int.one); // expect: PCS0553
    }

    [View]
    void Draws()
    {
        map.color = Color.red;
        map.ClearAllTiles(); // expect: PCS0553
    }
}
