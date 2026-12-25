using PurrNet.Cheetah;
using UnityEngine;

// A read through a reference of what the method changes keeps the method on one thread (PCS0902): its fix reads the
// reference as the tick started, which is no read of this tick's values.
public class Chaser : SimulatedIdentity
{
    public Chaser leader;
    public Chaser rival;
    public float pace;
    public int rank;

    // Changes its own Chaser, and asks of another's and reads it
    [Simulate]
    void Follow()
    {
        if (leader == null) return;
        pace = leader.pace * 0.9f;
    }

    // Changes one through a reference, and reads another's
    [Simulate]
    void Demote()
    {
        if (rank > 3) leader.rank = rival.rank - 1;
    }

    // Handed to a helper that reads it
    [Simulate]
    void Match() => pace = Half(rival);

    static float Half(Chaser of) => of.pace / 2;

    // Its place, where the method moves its own
    [Simulate]
    void Close() => transform.localPosition = leader.transform.localPosition * 0.5f;
}
