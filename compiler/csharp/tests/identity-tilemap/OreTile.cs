// A tile class of the game's own: a tile, and what it says beside it (Lowerer.Unity.Tilemaps, TileRow).

using UnityEngine;
using UnityEngine.Tilemaps;

[CreateAssetMenu]
public class OreTile : Tile
{
    public int hardness = 3;
    public TileBase leaves;
    [SerializeField] int worth;

    public int Worth => worth * hardness;

    public bool Breaks(int power) => power >= hardness && this != null;
}
