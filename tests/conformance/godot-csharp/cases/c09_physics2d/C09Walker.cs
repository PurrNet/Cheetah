using Godot;
using PurrNet.Cheetah;

public partial class C09Walker : SimulatedCharacterBody2D
{
    public int Ticks;
    public int FloorTicks;

    [Simulate]
    void Step()
    {
        Ticks += 1;
        Velocity = new Vector2(2.5f, -5.0f);
        MoveAndSlide();
        if (IsOnFloor())
            FloorTicks += 1;
    }
}
