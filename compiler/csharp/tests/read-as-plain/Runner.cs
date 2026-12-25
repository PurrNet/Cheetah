using System.Collections.Generic;
using PurrNet.Cheetah;

// The simulation, which runs plain C# of other files by a call, through another, and through a property of its own.
public class Runner : SimulatedIdentity
{
    public List<int> weights = new List<int>();
    public int phase;
    public int heavy;
    public int scored;
    public int stepped;

    public Pack pack = new Pack();
    public int many;
    public int odd;

    int Loaded => Helpers.Loaded(weights, 3);

    [Simulate]
    void Step()
    {
        weights.Add(phase % 7);
        heavy = Helpers.Heavy(weights);
        scored = Score.Of(phase);
        stepped = Loaded;
        pack.items.Add(phase % 5);
        many = pack.Many(2);
        odd = (new Tally(weights) + phase).odd;
        phase++;
    }
}
