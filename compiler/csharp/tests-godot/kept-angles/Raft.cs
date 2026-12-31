using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// A body's, and a system's
public partial class Raft : SimulatedAnimatableBody3D
{
    public float Tilt;

    [Simulate]
    void Rock()
    {
        Rotation += new Vector3(0, 0, DeltaTime);
        Tilt = Rotation.Z;
        GlobalRotation += new Vector3(0, DeltaTime, 0);
    }
}
