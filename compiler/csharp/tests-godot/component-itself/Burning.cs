using Godot;
using PurrNet.Cheetah;

// A SimulatedComponent is a node of its own, as in Godot: its parent is the node it's on, and freeing it takes it off
// that one, with what its class extends and what extends it.
public partial class Burning : SimulatedComponent
{
    public int Ticks;
    public bool High;

    [Simulate]
    void Burn()
    {
        Ticks++;
        if (GetParent() is Ogre ogre) ogre.Health--;
        High = GetParent().GetParent() != null;
        if (Ticks == 10) QueueFree();
        if (Ticks == 20) GetParent().QueueFree();
    }

    [Command]
    public void Spread([Sender] PlayerID sender = default)
    {
        foreach (var one in Match.FindAll<Burning>())
            if (one != this && one.GetParent() != GetParent()) one.QueueFree();
    }
}
