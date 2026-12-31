// Unity's tilemaps, as far as the simulation's code can use them and the lowering's tests name them, written by hand from
// Unity's documented names (Lowering/Lowerer.Unity.Tilemaps.cs). Nothing here has a tile.

using System;

namespace UnityEngine.Tilemaps
{
    [Flags]
    public enum TileFlags { None = 0, LockColor = 1, LockTransform = 2, LockAll = 3, InstantiateGameObjectRuntimeOnly = 4, KeepGameObjectRuntimeOnly = 8 }

    public abstract class TileBase : ScriptableObject { }

    public class Tile : TileBase
    {
        public enum ColliderType { None = 0, Sprite = 1, Grid = 2 }
        public Color color { get; set; }
        public Matrix4x4 transform { get; set; }
        public TileFlags flags { get; set; }
        public ColliderType colliderType { get; set; }
        public Sprite sprite { get; set; }
        public GameObject gameObject { get; set; }
    }

    public struct TileChangeData
    {
        public Vector3Int position { get; set; }
        public TileBase tile { get; set; }
        public Color color { get; set; }
        public Matrix4x4 transform { get; set; }
        public TileChangeData(Vector3Int position, TileBase tile, Color color, Matrix4x4 transform) : this() { }
    }

    public sealed class Tilemap : GridLayout
    {
        public Grid layoutGrid => null;
        public Color color { get; set; }
        public Vector3 tileAnchor { get; set; }
        public BoundsInt cellBounds => default;
        public Vector3Int origin { get; set; }
        public Vector3Int size { get; set; }
        public float animationFrameRate { get; set; }
        public Vector3 GetCellCenterLocal(Vector3Int position) => default;
        public Vector3 GetCellCenterWorld(Vector3Int position) => default;
        public TileBase GetTile(Vector3Int position) => null;
        public T GetTile<T>(Vector3Int position) where T : TileBase => null;
        public TileBase[] GetTilesBlock(BoundsInt bounds) => null;
        public int GetTilesRangeCount(Vector3Int startPosition, Vector3Int endPosition) => 0;
        public bool HasTile(Vector3Int position) => false;
        public void SetTile(Vector3Int position, TileBase tile) { }
        public void SetTile(TileChangeData tileChangeData, bool ignoreLockFlags) { }
        public void SetTiles(Vector3Int[] positionArray, TileBase[] tileArray) { }
        public void SetTiles(TileChangeData[] tileChangeDataArray, bool ignoreLockFlags) { }
        public void SetTilesBlock(BoundsInt position, TileBase[] tileArray) { }
        public void RefreshTile(Vector3Int position) { }
        public void RefreshAllTiles() { }
        public void SwapTile(TileBase changeTile, TileBase newTile) { }
        public bool ContainsTile(TileBase tileAsset) => false;
        public int GetUsedTilesCount() => 0;
        public int GetUsedTilesNonAlloc(TileBase[] usedTiles) => 0;
        public Sprite GetSprite(Vector3Int position) => null;
        public Matrix4x4 GetTransformMatrix(Vector3Int position) => default;
        public void SetTransformMatrix(Vector3Int position, Matrix4x4 transform) { }
        public Color GetColor(Vector3Int position) => default;
        public void SetColor(Vector3Int position, Color color) { }
        public TileFlags GetTileFlags(Vector3Int position) => default;
        public void SetTileFlags(Vector3Int position, TileFlags flags) { }
        public void AddTileFlags(Vector3Int position, TileFlags flags) { }
        public void RemoveTileFlags(Vector3Int position, TileFlags flags) { }
        public GameObject GetInstantiatedObject(Vector3Int position) => null;
        public void SetColliderType(Vector3Int position, Tile.ColliderType colliderType) { }
        public Tile.ColliderType GetColliderType(Vector3Int position) => default;
        public void FloodFill(Vector3Int position, TileBase tile) { }
        public void BoxFill(Vector3Int position, TileBase tile, int startX, int startY, int endX, int endY) { }
        public void InsertCells(Vector3Int position, Vector3Int insertCells) { }
        public void DeleteCells(Vector3Int position, Vector3Int deleteCells) { }
        public void ClearAllTiles() { }
        public void ResizeBounds() { }
        public void CompressBounds() { }
    }
}

namespace UnityEngine
{
    public class GridLayout : Behaviour
    {
        public Vector3 cellSize => default;
        public Vector3 cellGap => default;
        public Vector3 CellToLocal(Vector3Int cellPosition) => default;
        public Vector3Int LocalToCell(Vector3 localPosition) => default;
        public Vector3 CellToLocalInterpolated(Vector3 cellPosition) => default;
        public Vector3 LocalToCellInterpolated(Vector3 localPosition) => default;
        public Vector3 CellToWorld(Vector3Int cellPosition) => default;
        public Vector3Int WorldToCell(Vector3 worldPosition) => default;
        public Vector3 LocalToWorld(Vector3 localPosition) => default;
        public Vector3 WorldToLocal(Vector3 worldPosition) => default;
        public Vector3 GetLayoutCellCenter() => default;
    }

    public sealed class Grid : GridLayout
    {
        public Vector3 GetCellCenterLocal(Vector3Int position) => default;
        public Vector3 GetCellCenterWorld(Vector3Int position) => default;
    }

    // Unity's, whose members the lowering reads (UnityEngine.Math.cs has the types it is made of)
    public struct BoundsInt : IEquatable<BoundsInt>
    {
        public int x { get; set; }
        public int y { get; set; }
        public int z { get; set; }
        public Vector3 center => default;
        public Vector3Int min { get; set; }
        public Vector3Int max { get; set; }
        public int xMin { get; set; }
        public int yMin { get; set; }
        public int zMin { get; set; }
        public int xMax { get; set; }
        public int yMax { get; set; }
        public int zMax { get; set; }
        public Vector3Int position { get; set; }
        public Vector3Int size { get; set; }
        public BoundsInt(int xMin, int yMin, int zMin, int sizeX, int sizeY, int sizeZ) : this() { }
        public BoundsInt(Vector3Int position, Vector3Int size) : this() { }
        public void SetMinMax(Vector3Int minPosition, Vector3Int maxPosition) { }
        public void ClampToBounds(BoundsInt bounds) { }
        public bool Contains(Vector3Int position) => false;
        public PositionEnumerator allPositionsWithin => default;
        public static bool operator ==(BoundsInt lhs, BoundsInt rhs) => false;
        public static bool operator !=(BoundsInt lhs, BoundsInt rhs) => false;
        public override bool Equals(object other) => false;
        public bool Equals(BoundsInt other) => false;
        public override int GetHashCode() => 0;

        public struct PositionEnumerator : System.Collections.Generic.IEnumerator<Vector3Int>
        {
            public PositionEnumerator GetEnumerator() => this;
            public bool MoveNext() => false;
            public void Reset() { }
            public Vector3Int Current => default;
            object System.Collections.IEnumerator.Current => null;
            void IDisposable.Dispose() { }
        }
    }
}
