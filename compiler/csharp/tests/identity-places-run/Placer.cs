using PurrNet.Cheetah;
using UnityEngine;

public class Placer : SimulatedIdentity
{
    [Simulate]
    void Place() => transform.SetPositionAndRotation(new Vector3(1, 2, 3), Quaternion.Euler(0, 90, 0));
}
