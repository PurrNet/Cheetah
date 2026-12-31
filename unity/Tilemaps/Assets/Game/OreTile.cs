using UnityEngine;
using UnityEngine.Tilemaps;

// A tile of the game's own, which says how hard it is and what's left where it was
public class OreTile : Tile
{
    public int hardness = 3;
    public TileBase leaves;
}
