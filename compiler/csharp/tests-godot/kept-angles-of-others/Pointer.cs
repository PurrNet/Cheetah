using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "KeptAnglesOfOthers", tickRate = 60)]

namespace Game;

public struct Main : IScene { }

// Turns a node that only a scene has, so no line of the game's own names what keeps its angles
public partial class Pointer : SimulatedIdentity
{
    [Export] public Node3D Arm;
    public Vector3 Seen;

    [Simulate]
    void Point()
    {
        if (Arm == null)
            return;
        Arm.Rotation += new Vector3(DeltaTime, 0, 0);
        Seen = Arm.Rotation;
    }
}
