using PurrNet.Cheetah;
using UnityEngine;

// Asks where any object is under its parent, for which the match has the plain objects above others that move, turn or
// size them. No scene of the cases has one: each plays with it in the project as it does without it (hosts/unity.mjs, --beside)
public class AsksPlaces : SimulatedIdentity
{
    public Transform one;
    public Vector3 at;

    [Simulate] void OnTick()
    {
        if (one != null) at = one.localPosition;
    }
}
