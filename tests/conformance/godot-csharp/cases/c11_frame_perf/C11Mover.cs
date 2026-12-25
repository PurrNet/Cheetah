using Godot;
using PurrNet.Cheetah;

[assembly: Settings(title = "C11FramePerf", tickRate = 60)]

public struct Main : IScene { }

public partial class C11Mover : SimulatedIdentity
{
    public float Phase;
    public float Speed = 1.5f;

    [Simulate]
    void Step()
    {
        Phase += Match.DeltaTime * Speed;
        Position = new Vector3(Mathf.Sin(Phase) * 5.0f, Position.Y, Mathf.Cos(Phase) * 5.0f);
    }
}
