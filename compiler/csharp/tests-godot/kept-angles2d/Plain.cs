using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// Never reads it back: a body's angle is a number, set as ever
public partial class Plain : SimulatedAnimatableBody2D
{
    [Export] public Saw Other;

    [Simulate]
    void Turn()
    {
        Rotation = DeltaTime;
        RotationDegrees = 90f;
        Other.Rotation = DeltaTime; // expect: PCS0938
    }
}
