using PurrNet.Cheetah;

public class Digger : SimulatedIdentity
{
    public int best;
    public Bag mine = new Bag();

    [Simulate]
    void Dig()
    {
        mine.hp++;
        if (mine.ores.Count < 4) mine.ores.Add(mine.hp);
        best = mine.Best(ore => ore > 2);
    }
}
