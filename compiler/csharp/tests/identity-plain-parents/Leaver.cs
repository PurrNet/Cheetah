using PurrNet.Cheetah;
using UnityEngine;

// "localPlace": it keeps its place under its parent
public class Leaver : SimulatedIdentity
{
    [Simulate] public void OnTick() => transform.SetParent(null, false);
}
