using PurrNet.Cheetah;

// An abstract class nothing derives from: its Tick calls Fire and reads Range, which no class gives code
public abstract class Tool : SimulatedIdentity
{
    public int uses;

    [Simulate]
    void Tick()
    {
        Fire(); // expect: PCS0501
        uses += Range; // expect: PCS0501
    }

    protected abstract void Fire();

    protected abstract int Range { get; }
}
