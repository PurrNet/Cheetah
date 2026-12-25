using Godot;
using PurrNet.Cheetah;

public partial class C08Mover : SimulatedAnimatableBody3D
{
    public int Ticks;

    [Simulate]
    void Step()
    {
        Ticks += 1;
        Position = Position + new Vector3(2.0f * Match.DeltaTime, 0.0f, 0.0f);
    }
}
