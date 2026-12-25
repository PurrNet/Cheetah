using PurrNet.Cheetah;
using UnityEngine;

// A rotation set in the world: under a turned parent, its own is what undoes the parent's
public class Facer : SimulatedIdentity
{
    [Simulate]
    void Face() => transform.rotation = Quaternion.identity;
}
