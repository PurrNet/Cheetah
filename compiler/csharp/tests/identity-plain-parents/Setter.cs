using PurrNet.Cheetah;
using UnityEngine;

// "localPlace"
public class Setter : SimulatedIdentity
{
    [Simulate] public void OnTick() => transform.SetLocalPositionAndRotation(Vector3.zero, Quaternion.identity);
}
