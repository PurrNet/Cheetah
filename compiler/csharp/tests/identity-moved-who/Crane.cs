using PurrNet.Cheetah;
using UnityEngine;

// Moves what is under it, which it finds there
public class Crane : SimulatedIdentity
{
    private Transform hook;

    [Simulate]
    void Lower()
    {
        hook = transform.GetChild(0);
        Hook().localPosition = new Vector3(0, -1, 0); // expect: PCS0903
    }

    Transform Hook() => hook;
}
