using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Tilemaps;

// A body made of tiles, its map on a child of it
public class Raft : SimulatedIdentity
{
    public Tilemap map;

    [Command]
    public void Dig(Vector3Int cell, [Sender] PlayerID sender = default) => map.SetTile(cell, null);

    [Command]
    public void Sink([Sender] PlayerID sender = default) => Destroy(gameObject);
}
