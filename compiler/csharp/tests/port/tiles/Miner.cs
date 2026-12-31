using UnityEngine;
using UnityEngine.Tilemaps;

// One who digs through a Tilemap: the match reads and sets the tiles of the same component, so its lines stay as they are.
public class Miner : MonoBehaviour
{
    public Tilemap ground;
    public TileBase rubble;
    [SerializeField] float every = 0.5f;
    float next;
    int dug;

    void Update()
    {
        if (Time.time < next)
            return;
        next = Time.time + every;
        var cell = ground.WorldToCell(transform.position + Vector3.down);
        if (!ground.HasTile(cell))
            return;
        dug++;
        ground.SetTile(cell, null);
        ground.SetTile(cell + Vector3Int.down, rubble);
        ground.SetColor(cell + Vector3Int.down, Color.gray);
    }
}
