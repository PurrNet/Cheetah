using Godot;
using PurrNet.Cheetah;

// One whose node's Motion Mode is Floating in compiler/tests/e2e/godot_character2d.purr
public partial class Drifts2D : SimulatedCharacterBody2D
{
    public Vector2 Speed;
    public int Walls;
    public int Floors;

    [Simulate]
    void Step()
    {
        Velocity = Speed;
        MoveAndSlide();
        if (IsOnWall()) Walls += 1;
        if (IsOnFloor() || IsOnCeiling()) Floors += 1;
        Speed = Velocity;
    }
}
