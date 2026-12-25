using Godot;
using PurrNet.Cheetah;

// One whose node's Motion Mode is Floating in compiler/tests/e2e/godot_character3d.purr
public partial class Drifts3D : SimulatedCharacterBody3D
{
    public Vector3 Speed;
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
