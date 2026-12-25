using PurrNet.Cheetah;

// What goes under a rack
public class Slot : SimulatedIdentity
{
    public int items;

    [Simulate]
    void Fill() => items++;
}
