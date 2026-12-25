using PurrNet.Cheetah;

public class Torch : SimulatedIdentity
{
    public int number;
    public int ticks;

    // In its first tick, the second torch is given a Burning, with its values where it is added, and sends it what
    // its handler does with them once it is there
    [Simulate]
    void Tick()
    {
        ticks += 1;
        if (number != 1 || ticks != 1) return;
        AddComponent(new Burning { heat = 7 });
        entity.Send(new Lit { by = 5 });
    }
}
