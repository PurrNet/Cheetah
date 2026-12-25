using PurrNet.Cheetah;
using UnityEngine;

// A lambda's GameObject parameter is the entity where a list's own method or a LINQ chain hands it each object of a
// list the simulation keeps (active-off; identity-active-pool runs those): one handed through anything else stays
// Unity's, and what is refused of it says which hands it the entity
public partial class Sweeper : SimulatedIdentity
{
    public GameObject[] crates;
    public int seen;

    [Simulate]
    void Update()
    {
        if (System.Array.Exists(crates, o => o.activeSelf)) seen += 1; // expect: PCS0542
    }
}
