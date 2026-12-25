using PurrNet.Cheetah;

[assembly: Settings(title = "C09Physics2D", tickRate = 60)]

public struct Main : IScene { }

public partial class C09Crate : SimulatedRigidBody2D
{
    public int Ticks;
    public int SolidTouched;

    [Simulate]
    void Step()
    {
        Ticks += 1;
    }

    [On<Events.Touched2D>]
    void OnTouched(Events.Touched2D t)
    {
        SolidTouched += 1;
    }
}
