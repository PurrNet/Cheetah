using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Tilemaps;

// Asks a tilemap where its cells are and its grid where it stands, and digs one cell out halfway
public class Digger2D : SimulatedIdentity
{
    public Tilemap map;
    public Transform grid;
    public Vector3 localAt, at, middle, cell, back;
    public bool there;
    int ticks;

    [Simulate]
    void FixedUpdate()
    {
        var dug = new Vector3Int(1, -1, 0);
        if (++ticks == 60) map.SetTile(dug, null);
        localAt = grid.localPosition;
        at = grid.position;
        middle = map.GetCellCenterWorld(dug);
        var found = map.WorldToCell(middle);
        cell = new Vector3(found.x, found.y, found.z);
        back = map.transform.InverseTransformPoint(middle);
        there = map.HasTile(dug);
    }
}
