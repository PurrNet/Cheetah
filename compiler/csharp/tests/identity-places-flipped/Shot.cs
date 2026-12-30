using PurrNet.Cheetah;
using UnityEngine;

// What a gun shoots, under it
public class Shot : SimulatedIdentity
{
    public Vector3 angles;

    [Simulate]
    void Look() => angles = transform.eulerAngles;
}
