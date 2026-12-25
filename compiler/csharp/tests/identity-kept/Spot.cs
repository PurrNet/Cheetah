using PurrNet.Cheetah;

// One of the Keeper's children, which the Keeper calls a method of each tick
public class Spot : SimulatedIdentity
{
    public int visits;

    public void Visit(int by) { visits += by; }
}
