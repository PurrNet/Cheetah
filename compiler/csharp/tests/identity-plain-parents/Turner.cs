using PurrNet.Cheetah;
using UnityEngine;

// "localPlace"
public class Turner : SimulatedIdentity
{
    [Simulate] public void OnTick() => transform.localRotation = Quaternion.identity;
}
