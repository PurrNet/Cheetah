using PurrNet.Cheetah;
using UnityEngine;

// A Transform's angles, read: `transform.localEulerAngles` is `transform.localRotation.eulerAngles` and
// `transform.eulerAngles` is `transform.rotation.eulerAngles`, each pair one line of the simulation's.
public class Compass : SimulatedIdentity
{
    public Compass seen;
    public Vector3 own, ownLong, world, worldLong, others, othersWorld;
    public float far, told;

    [Simulate]
    void Own()
    {
        own = transform.localEulerAngles;
        ownLong = transform.localRotation.eulerAngles;
    }

    [Simulate]
    void World()
    {
        world = transform.eulerAngles;
        worldLong = transform.rotation.eulerAngles;
    }

    [Simulate]
    void Sees()
    {
        if (seen == null) return; // expect: PCS0902
        others = seen.transform.localEulerAngles;
        othersWorld = seen.transform.eulerAngles;
        othersWorld += seen.transform.rotation.eulerAngles;
    }

    // Another's angles given to a field of the other's: read in front of the change, which reads nothing itself
    [Simulate]
    void Tells()
    {
        if (seen == null) return; // expect: PCS0906
        seen.told = seen.transform.localEulerAngles.y + seen.transform.eulerAngles.x;
    }

    // A Transform kept through `?.` and `??` is the entity it is of: the one seen, or the code's own
    [Simulate]
    void Stands()
    {
        var at = seen?.transform ?? transform; // expect: PCS0902
        far = at.localPosition.x;
    }
}
