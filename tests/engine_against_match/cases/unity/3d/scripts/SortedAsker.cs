using System;
using PurrNet.Cheetah;
using UnityEngine;

// All a ray meets, sorted by a comparison
public class SortedAsker : SimulatedIdentity
{
    public int count;
    public float first, second;

    [Simulate]
    void FixedUpdate()
    {
        RaycastHit[] hits = Physics.RaycastAll(transform.position, Vector3.right, 100f);
        Array.Sort(hits, (a, b) => a.distance.CompareTo(b.distance));
        count = hits.Length;
        first = count > 0 ? hits[0].distance : -1;
        second = count > 1 ? hits[1].distance : -1;
    }
}
