// On the ledge: what the Grounder's ray finds under it counts on it (hit.collider.GetComponent<Target>()). It reads
// Physics.gravity, and sets it once it has been hit more than three times, which hands it the package's world to
// change: it runs on one thread (threads.expected).

using PurrNet.Cheetah;
using UnityEngine;

public class Target : SimulatedIdentity
{
    public int hits;
    public float fall;

    [Simulate]
    void Weigh()
    {
        fall = Physics.gravity.y; // -10, the package's, until it is set
        if (hits > 3)
            Physics.gravity = new Vector3(0, -4.9f, 0);
    }
}
