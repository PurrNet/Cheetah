using Godot;
using PurrNet.Cheetah;

public partial class Ogre : SimulatedIdentity
{
    public Burning Burning;
    public SimulatedComponent Any;
    public int Under;

    [Simulate]
    void Look()
    {
        Under = Burning.GetChildCount(); // expect: PGC0003
        Burning.Reparent(this); // expect: PGC0007
        Any.QueueFree(); // expect: PCS0512
    }
}
