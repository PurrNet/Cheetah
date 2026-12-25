using PurrNet.Cheetah;

public partial class C08Probe : SimulatedRigidBody3D
{
    public int Ticks;

    [Simulate]
    void Step()
    {
        Ticks += 1;
    }
}
