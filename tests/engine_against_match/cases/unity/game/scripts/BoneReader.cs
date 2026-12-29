using PurrNet.Cheetah;
using UnityEngine;

// Where a hand is, as a gun's muzzle is read
public class BoneReader : SimulatedIdentity
{
    public Transform hand;
    public Vector3 at, up;

    [Simulate]
    void FixedUpdate()
    {
        at = hand.position;
        up = hand.up;
    }
}
