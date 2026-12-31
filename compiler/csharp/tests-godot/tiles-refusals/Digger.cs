using Godot;
using PurrNet.Cheetah;

// What of a TileMapLayer isn't in the match, each with what to write instead
public partial class Digger : SimulatedIdentity2D
{
    [Export] public TileMapLayer Ground;
    [Export] public Digger Other;
    [Export] public TileMap Old;
    [Export] public TileSet Tiles;
    public TileData Kept;
    public Godot.Collections.Array<Vector2I> Cells = new();
    public int Seen;
    public string Which = "hardness";

    [Simulate]
    void Tick()
    {
        Ground.Visible = false; // expect: PGC0207
        Ground.Hide(); // expect: PGC0207
        Ground.Modulate = Colors.Red; // expect: PGC0207
        Ground.TileSet = null; // expect: PGC0207
        Ground.SetPattern(Vector2I.Zero, Ground.GetPattern(new Godot.Collections.Array<Vector2I>())); // expect: PGC0207
        Ground.UpdateInternals(); // expect: PGC0207
        Ground.FixInvalidTiles(); // expect: PGC0207
        Ground.SetCellsTerrainConnect(Ground.GetUsedCells(), 0, 0); // expect: PGC0207
        Seen = Ground.GetCoordsForBodyRid(default).X; // expect: PGC0207
        Seen = Ground.GetCellSourceId(Vector2I.Zero, true); // expect: PGC0207
        Ground.Enabled |= Seen > 2; // expect: PGC0207
        Seen = Ground.TileSet.GetSourceCount(); // expect: PGC0207
        var data = Ground.GetCellTileData(Vector2I.Zero);
        data.Terrain = 2; // expect: PGC0207
        data.Modulate = Colors.Red; // expect: PGC0207
        Seen = data.ZIndex; // expect: PGC0207
        Seen = data.GetCollisionPolygonPoints(0, 0).Length; // expect: PGC0207
        data.SetCustomData("hardness", 2); // expect: PGC0207
        var hardness = data.GetCustomData("hardness"); // expect: PGC0207
        Seen = (int)data.GetCustomData(Which); // expect: PGC0207
        var scene = (PackedScene)data.GetCustomData("scene"); // expect: PGC0207
        Seen = data.GetCollisionPolygonsCount(Seen); // expect: PGC0207
        GetNode<TileMapLayer>(Which).Clear(); // expect: PGC0207
        Other.GetNode<TileMapLayer>("Ground").Clear(); // expect: PGC0207
        var made = new TileMapLayer(); // expect: PGC0207
        Old.EraseCell(0, Vector2I.Zero); // expect: PCS0548
        View(() => Ground.Hide()); // expect: PCS0544
        Kept = data; // expect: PCS0510
        Cells = Ground.GetUsedCells(); // expect: PCS0510
    }

    public override void _Process(double delta)
    {
        Ground.Modulate = Colors.Red;
        Ground.Visible = Seen > 2;
        if (Seen > 3) Ground.EraseCell(Vector2I.Zero); // expect: PCS0506
        Ground.Enabled = false; // expect: PCS0506
    }
}
