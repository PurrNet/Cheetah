using UnityEngine;
using UnityEngine.Tilemaps;

// A tile that's another by what's beside it, as a Rule Tile is: a post, or a rail where there's more of it on both sides
public class FenceTile : TileBase
{
    public Sprite post, rail;

    public override void RefreshTile(Vector3Int position, ITilemap tilemap)
    {
        for (var x = -1; x <= 1; x++) tilemap.RefreshTile(position + new Vector3Int(x, 0, 0));
    }

    public override void GetTileData(Vector3Int position, ITilemap tilemap, ref TileData tileData)
    {
        var between = tilemap.GetTile(position + Vector3Int.left) == this && tilemap.GetTile(position + Vector3Int.right) == this;
        tileData.sprite = between ? rail : post;
        tileData.colliderType = Tile.ColliderType.Sprite;
        tileData.flags = TileFlags.LockAll;
        tileData.transform = Matrix4x4.identity;
        tileData.color = Color.white;
    }
}
