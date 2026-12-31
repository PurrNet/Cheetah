using Godot;
using PurrNet.Cheetah;

// A tile's data in each way C# asks whether there is one, and what a layer is named by
public partial class Miner : SimulatedIdentity2D
{
    [Export] public TileMapLayer[] Layers;
    TileMapLayer ground;
    public int Found;
    public float Worth;
    public bool Rich;
    public string Said = "";
    public Vector2 Push;
    public Color Tint;
    public TileSet.CellNeighbor Side;

    public override void _Ready() => ground = GetNode<TileMapLayer>("%Ground");

    [Command]
    void Dig(Vector2I cell, TileSet.CellNeighbor toward, [Sender] PlayerID sender = default)
    {
        if (ground.GetCellTileData(cell) is TileData data)
            Worth += (float)data.GetCustomData("worth") * data.Probability;
        TileData there = ground.GetCellTileData(cell);
        if (there is null) return;
        Found += there?.TerrainSet ?? -1;
        Rich = (bool)there.GetCustomData("rich") || there.GetCustomDataByLayerId(1).AsBool();
        Said = (string)there.GetCustomData("Name of it");
        Push = there.GetCustomData("push").As<Vector2>();
        Tint = there.GetCustomData("tint").AsColor();
        long many = there.GetCustomData("hardness").AsInt64();
        if (many > 3 && IsRich(there)) ground.EraseCell(Beyond(ground, cell, toward));
        Side = TileSet.CellNeighbor.TopRightCorner;
        ground.Position = new Vector2(8, 8);
        ground.GlobalRotation += 0.5f;
        if (ground.Position.X > Position.X && ground.GlobalPosition.Y > 0 && ground.Rotation < 1f) ground.Clear();
    }

    static bool IsRich(TileData data) => data != null && (int)data.GetCustomData("hardness") > 5;

    static Vector2I Beyond(TileMapLayer layer, Vector2I cell, TileSet.CellNeighbor toward) => layer.GetNeighborCell(layer.GetNeighborCell(cell, toward), toward);

    [Simulate]
    void Tick()
    {
        foreach (var layer in Layers)
        {
            if (layer == null || !layer.Enabled || !layer.CollisionEnabled) continue;
            foreach (Vector2I cell in layer.GetUsedCells())
                if (!Any(layer, cell)) layer.SetCell(cell, 0, layer.GetCellAtlasCoords(cell) + Vector2I.Right, layer.GetCellAlternativeTile(cell));
        }
    }

    bool Any(TileMapLayer layer, Vector2I cell)
    {
        foreach (var beside in layer.GetSurroundingCells(cell))
            if (layer.GetCellSourceId(beside) >= 0) return true;
        return false;
    }

    public override void _Process(double delta) => Visible = ground.GetCellSourceId(Vector2I.Zero) != -1;
}
