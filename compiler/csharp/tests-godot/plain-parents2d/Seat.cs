using Godot;
using PurrNet.Cheetah;

// Of a class whose nodes are all in the open: its own places are its Transform's
public partial class Seat : SimulatedIdentity2D
{
    public Vector2 At;

    [Simulate]
    void Step() => At = Position;
}
