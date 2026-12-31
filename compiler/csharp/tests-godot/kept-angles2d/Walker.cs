using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

public partial class Walker : SimulatedCharacterBody2D
{
    public float Seen;

    [Simulate]
    void Walk()
    {
        Rotation += DeltaTime;
        if (DeltaTime < 1f) MoveAndSlide();
        Seen = Rotation;
    }
}
