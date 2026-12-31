using PurrNet.Cheetah;
using UnityEngine;

// Asks what is above any object and beside it, for which the match has every plain object above another. No scene of the
// cases has one, as AsksPlaces
public class AsksParents : SimulatedIdentity
{
    public Transform one, above;
    public int at;

    [Simulate] void OnTick()
    {
        if (one == null) return;
        above = one.parent;
        at = one.GetSiblingIndex();
    }
}
