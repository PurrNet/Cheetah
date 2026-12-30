// Unity's tilemaps, as far as the lowering's tests name them, written by hand from Unity's documented names: what the
// simulation's code is told of a tile it sets or reads (Lowering/Lowerer.Unity.Tilemaps.cs). Nothing here has a tile.

namespace UnityEngine.Tilemaps
{
    public abstract class TileBase : ScriptableObject { }

    public class Tile : TileBase
    {
        public enum ColliderType { None = 0, Sprite = 1, Grid = 2 }
    }

    public sealed class Tilemap : GridLayout
    {
        public Color color { get; set; }
        public TileBase GetTile(Vector3Int position) => null;
        public bool HasTile(Vector3Int position) => false;
        public void SetTile(Vector3Int position, TileBase tile) { }
        public void SetTiles(Vector3Int[] positionArray, TileBase[] tileArray) { }
        public void SwapTile(TileBase changeTile, TileBase newTile) { }
        public void ClearAllTiles() { }
        public void SetColor(Vector3Int position, Color color) { }
        public void SetColliderType(Vector3Int position, Tile.ColliderType colliderType) { }
    }
}

namespace UnityEngine
{
    public class GridLayout : Behaviour
    {
        public Vector3Int WorldToCell(Vector3 worldPosition) => default;
        public Vector3 CellToWorld(Vector3Int cellPosition) => default;
    }
}
