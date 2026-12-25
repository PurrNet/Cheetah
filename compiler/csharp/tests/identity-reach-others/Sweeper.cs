using PurrNet.Cheetah;

// The rows of a FindAll, each marked: their transforms and their Armor
public class Sweeper : SimulatedIdentity
{
    public int swept;
    public float heights;

    [Simulate]
    void Sweep()
    {
        swept += 1;
        if (swept % 3 != 0)
            return;
        heights = 0;
        foreach (var e in FindAll<Enemy>())
        {
            e.Mark(); // expect: PCS0903
            heights += e.Height();
        }
    }
}
