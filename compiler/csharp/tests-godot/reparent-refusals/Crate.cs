using Godot;
using PurrNet.Cheetah;

public partial class Crate : SimulatedRigidBody3D
{
    public int Hits;

    [Simulate]
    void Fall()
    {
        Hits += 1;
        if (Hits == 5)
            Reparent(null); // expect: PGC0007
    }
}
