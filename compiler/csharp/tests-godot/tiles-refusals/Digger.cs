// Godot's TileMapLayer in simulated code. A View changes a tile's picture alone, and the match keeps the collision the build
// has, so a line that sets cells is told so with what to do, and one that only hides the layer isn't.

using Godot;
using PurrNet.Cheetah;

public partial class Digger : SimulatedIdentity
{
    [Export] public TileMapLayer Tiles;
    public int Dug;

    [Simulate]
    void Tick()
    {
        Dug += 1;
        Tiles.EraseCell(new Vector2I(Dug, 0)); // expect: PCS0548
        Tiles.Visible = false; // expect: PCS0548
        View(() => Tiles.Clear());
    }
}
