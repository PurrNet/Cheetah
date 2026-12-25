using PurrNet.Cheetah;

// ...and where an entity of the method's own is an Enemy too (Game.cs spawns the Brute with one), the read may be of
// what it changes after all: which the schedule says, and the hint with it
public class Brute : SimulatedIdentity
{
    public Enemy target;

    [Simulate]
    void Leech()
    {
        if (target == null) return;
        GetComponent<Health>().hp += target.GetComponent<Health>().hp > 0 ? 1 : 0; // expect: PCS0902 PCS0938
    }
}
