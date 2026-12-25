// On the ledge: what the Grounder2D's ray finds under it counts on it (hit.collider.GetComponent<Target2D>()). It reads
// Physics2D.gravity, and sets it once it has been hit more than three times, which hands it the package's world to
// change.

using PurrNet.Cheetah;
using UnityEngine;

public class Target2D : SimulatedIdentity
{
    public int hits;
    public float fall;

    [Simulate]
    void Weigh()
    {
        fall = Physics2D.gravity.y; // -10, the package's, until it is set
        if (hits > 3)
            Physics2D.gravity = new Vector2(0, -4.9f);
    }
}
