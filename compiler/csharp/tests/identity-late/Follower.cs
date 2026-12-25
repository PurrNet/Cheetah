using PurrNet.Cheetah;
using UnityEngine;

// A follower that reads where its leader went this tick: its file comes before the Leader's, whose Update would run
// after it in the files' order, and its LateUpdate runs after every Update and FixedUpdate of the tick.
public class Follower : SimulatedIdentity
{
    public Leader leader;
    public float seen;
    public int lateAt;

    [Simulate]
    void LateUpdate(ref Stamps stamps)
    {
        seen = leader.x; // expect: PCS0938
        stamps.next += 1;
        lateAt = stamps.next;
    }
}
