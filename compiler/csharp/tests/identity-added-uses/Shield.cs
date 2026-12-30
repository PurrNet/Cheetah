using PurrNet.Cheetah;
using UnityEngine;

public class Shield : SimulatedIdentity
{
    public int power = 1;
    public int boosts;
    public int ticks; // The ticks it has been in the match for: its own methods run from the one after it is added

    public bool Up => power > 0;

    public void Boost(int by)
    {
        power += by;
        boosts++;
    }

    public int Doubled() => power * 2;

    [Simulate]
    void Count() => ticks++;
}
