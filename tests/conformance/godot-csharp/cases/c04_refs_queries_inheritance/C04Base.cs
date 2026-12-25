using Godot;
using PurrNet.Cheetah;

[assembly: Settings(title = "C04RefsQueriesInheritance", tickRate = 60)]

public struct Main : IScene { }

public partial class C04Base : SimulatedIdentity
{
    public int Steps;
    public int Bonus;

    public virtual int Stride()
    {
        return 1;
    }

    public virtual void Boost(int delta)
    {
        Bonus += delta;
    }

    [Simulate]
    void Tick()
    {
        Steps += 1;
        Position = Position + new Vector3(Stride() * Match.DeltaTime, 0.0f, 0.0f);
    }
}
