using PurrNet.Cheetah;
using UnityEngine;

// "localPlace"
public class Grower : SimulatedIdentity
{
    [Simulate] public void OnTick() => transform.localScale = Vector3.one;
}
