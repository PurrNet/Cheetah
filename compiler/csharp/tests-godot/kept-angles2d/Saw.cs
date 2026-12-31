using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

public partial class Saw : SimulatedAnimatableBody2D
{
    public float Seen;

    [Simulate]
    void Turn()
    {
        Rotation += 3f * DeltaTime;
        Rotation++;
        RotationDegrees += 3f * DeltaTime;
        Seen = Rotation;
        GlobalRotation += DeltaTime;
        Seen = GlobalRotationDegrees;
    }
}
