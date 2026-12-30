using Godot;
using PurrNet.Cheetah;
using System.Collections.Generic;
using System.Linq;

// The tiles of a TileMapLayer, read and changed in the match: one under this node, one the Inspector sets, a list of them, and
// what a body met
public partial class Digger : SimulatedCharacterBody2D
{
    const int Wall = 0;
    static readonly Vector2I Dirt = new Vector2I(1, 0);

    [Export] public TileMapLayer Ground;
    [Export] public TileMapLayer[] Floors;
    public int Dug;
    public Vector2I Last;
    public List<Vector2I> Near = new();

    [On<Events.Spawned>]
    void Fill()
    {
        Ground.Clear(); // expect: PCS0938
        Ground.SetCell(new Vector2I(2, 3), Wall, Dirt, 1);
        Ground.SetCell(new Vector2I(2, 4), Wall, Dirt);
        Ground.SetCell(new Vector2I(2, 5));
        Ground.SetCell(Last, Wall, null);
        Ground.SetCell(coords: Last, alternativeTile: (int)(TileSetAtlasSource.TransformFlipH | TileSetAtlasSource.TransformTranspose), sourceId: Wall, atlasCoords: Vector2I.Down);
        Vector2I? where = Dug > 2 ? Dirt : null;
        Ground.SetCell(Last, Wall, where);
        foreach (var floor in Floors)
        {
            floor.EraseCell(Vector2I.Zero); // expect: PCS0938
            floor.Enabled = false;
        }
    }

    [Simulate]
    void Step()
    {
        var cell = Ground.LocalToMap(Ground.ToLocal(GlobalPosition + new Vector2(0, 20))); // expect: PCS0938
        TileData tile = Ground.GetCellTileData(cell);
        if (tile != null && tile.GetCollisionPolygonsCount(0) > 0)
        {
            Dug += (int)tile.GetCustomData("hardness") + tile.Terrain;
            if (tile.HasCustomData("ore type") && tile.GetCustomData("ore type").AsString() == "gold") Dug += 10;
            Ground.EraseCell(cell);
        }
        if (Ground.GetCellSourceId(cell) == -1 && Ground.GetCellAtlasCoords(cell) == new Vector2I(-1, -1))
            Last = Ground.GetNeighborCell(cell, TileSet.CellNeighbor.BottomSide);
        var plants = GetNode<TileMapLayer>("Plants");
        foreach (var near in Ground.GetSurroundingCells(cell))
            if (Ground.GetCellAlternativeTile(near) != 0 || Ground.IsCellFlippedH(near))
                plants.SetCell(near, 1, new Vector2I(0, 2));
        Near = Ground.GetUsedCells().Where(c => c.Y == cell.Y).ToList(); // expect: PCS0916
        Velocity = new Vector2(plants.GetUsedCells().Count + plants.GetUsedCellsById(1).Count, plants.TileSet.TileSize.Y);
        Rect2I used = Ground.GetUsedRect();
        if (used.HasPoint(cell) && used.Area > 4) GlobalPosition = Ground.ToGlobal(Ground.MapToLocal(used.End));
        Ground.CollisionEnabled = !Ground.CollisionEnabled;
        Floors[0].Position += Vector2.Right; // expect: PCS0938
        if (MoveAndSlide())
            for (int i = 0; i < GetSlideCollisionCount(); i++)
            {
                var hit = GetSlideCollision(i);
                var layer = hit.GetCollider() as TileMapLayer;
                if (layer != null) layer.EraseCell(layer.LocalToMap(layer.ToLocal(hit.GetPosition() - hit.GetNormal())));
                if (hit.GetCollider() is TileMapLayer met) met.EraseCell(met.LocalToMap(met.ToLocal(hit.GetPosition())));
            }
    }
}
