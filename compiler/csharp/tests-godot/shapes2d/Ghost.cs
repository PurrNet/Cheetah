using Godot;
using PurrNet.Cheetah;

public partial class Ghost : SimulatedCharacterBody2D
{
    [Export] public CollisionShape2D Body;

    [Simulate]
    void Step()
    {
        Body.Disabled = Velocity.X > 3f;
        CollisionMask |= 4;
        MoveAndSlide();
    }
}
