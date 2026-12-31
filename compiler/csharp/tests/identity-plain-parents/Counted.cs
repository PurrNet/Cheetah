using PurrNet.Cheetah;
using UnityEngine;

// "siblings"
public class Counted : SimulatedIdentity
{
    public int at;

    [Simulate] public void OnTick() => at = transform.GetSiblingIndex();
}
