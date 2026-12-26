using PurrNet.Cheetah;
using UnityEngine;

public class Lever : SimulatedIdentity
{
    public Door door;

    [Simulate]
    void Pull()
    {
        door.transform.Rotate(0, 90, 0); // expect: PCS0903 PCS0938
    }
}
