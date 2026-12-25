using Godot;
using PurrNet.Cheetah;

public partial class C09Mover : SimulatedAnimatableBody2D
{
    public int Steps;
    public float XAt60;

    [Simulate]
    void Step()
    {
        Steps += 1;
        Position = Position + new Vector2(3.0f * Match.DeltaTime, 0.0f);
        if (Steps == 60)
            XAt60 = Position.X;
    }
}
