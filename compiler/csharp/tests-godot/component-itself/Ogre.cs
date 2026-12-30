using Godot;
using PurrNet.Cheetah;

public partial class Ogre : SimulatedIdentity
{
    [Export] public Burning Burning;
    [Export] public Blaze Blaze;
    public int Health = 100;
    public int Lit;

    [Simulate]
    void Look()
    {
        if (Burning != null) Lit = Burning.Ticks;
        if (Burning != null && Burning.GetParent() == this) Lit++;
        if (Burning != null && Health < 50) Burning.QueueFree();
        Blaze?.QueueFree();
    }
}
