using PurrNet.Cheetah;

public abstract class Vehicle : SimulatedIdentity
{
    public int moved;

    [Simulate] protected abstract void Drive();
    [Simulate, After(nameof(Drive))] void Measure() { moved++; }
}
