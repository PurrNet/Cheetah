using PurrNet.Cheetah;
using UnityEngine;

// Turns the crate back on in its sixth tick: Box3D.Off goes with UnityEngine.Inactive. Each tick it counts the bodies
// that move, as Unity's search finds them: the crate's while it is on (the floor's is static, which has no Rigidbody in
// Unity), none while it is off, as Unity's leaves an object that is off out, and the crate's with the search's `true`
public class Keeper : SimulatedIdentity
{
    public int ticks, found, foundOff;
    public Crate crate;

    [Simulate] public void OnTick()
    {
        ticks += 1;
        found = FindObjectsOfType<PurrRigidbody>().Length; // expect: PCS0933
        foundOff = FindObjectsOfType<PurrRigidbody>(true).Length; // expect: PCS0933
        if (ticks == 6) crate.gameObject.SetActive(true); // expect: PCS0938
    }
}
