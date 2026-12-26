using PurrNet.Cheetah;
using UnityEngine;

// A body goes to its place, which moves nothing on it
public class Reader : SimulatedIdentity
{
    public Transform watched;
    public Vector3 at;

    [Simulate]
    void Watch()
    {
        at = watched.position; // expect: PCS0938
    }
}
