// The baked NavMeshes are the match's: a View, which each machine runs for itself, asks before it, not in it.

using System.Collections.Generic;
using UnityEngine;
using PurrNet.Cheetah;

public class Asker : SimulatedIdentity
{
    public Vector3 goal;
    [Local] List<Vector3> drawn;

    [Simulate]
    void Shown()
    {
        View(() => Navigation.FindPath(transform.position, goal, drawn)); // expect: PCS0543
        View(() => Navigation.For("Large").FindPath(transform.position, goal, drawn)); // expect: PCS0543
    }
}
