using PurrNet.Cheetah;
using UnityEngine;

// "localPlace"
public class Slider : SimulatedIdentity
{
    [Simulate] public void OnTick() => transform.localPosition += Vector3.right;
}
