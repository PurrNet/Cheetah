using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// Of a class whose nodes are all in the open: its own places are its Transform's
public partial class Seat : SimulatedIdentity
{
    [Export] public Shelved On;
    public Vector3 At;

    [Simulate]
    void Step()
    {
        Position += Vector3.Right * DeltaTime;
        At = Position;
        if (On != null) At = On.Position;
    }
}
