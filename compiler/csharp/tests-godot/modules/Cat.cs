using Godot;
using PurrNet.Cheetah;

public partial class Cat : SimulatedIdentity
{
    public Cooldown Nap;
    public Leash Leash;

    [Simulate]
    void Step()
    {
        Nap.Tick();
        if (Nap.Use()) Leash.Tick(this);
    }
}
