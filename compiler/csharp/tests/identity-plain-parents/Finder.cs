using PurrNet.Cheetah;
using UnityEngine;

// "above"
public class Finder : SimulatedIdentity
{
    public bool held;

    [Simulate] public void OnTick() => held = transform.parent != null;
}
