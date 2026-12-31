using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// Godot works its angles out anew as it moves
public partial class Hero : SimulatedCharacterBody3D
{
    public Vector3 Seen;

    [Simulate]
    void Walk()
    {
        Rotation += new Vector3(DeltaTime, 0, 0);
        Seen = Rotation;
        if (MoveAndSlide())
            Seen = Rotation;
        Stop();
    }

    void Stop() => MoveAndSlide();
}
