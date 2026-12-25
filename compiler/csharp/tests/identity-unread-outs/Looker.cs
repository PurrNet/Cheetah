using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Looker : SimulatedIdentity
{
    public int seen;
    public Dictionary<int, int> marks = new Dictionary<int, int>();

    [Simulate]
    void Look()
    {
        // Whether the ray meets anything, its hit never read
        if (Physics.Raycast(transform.position, Vector3.down, out RaycastHit hit, 5f)) seen += 1;
        // ...and one read, beside it
        if (Physics.Raycast(transform.position, Vector3.down, out RaycastHit met, 5f)) seen += (int)met.distance;
        // Whether a key is there, its value never read
        if (marks.TryGetValue(3, out int mark)) seen += 100;
        marks[3] = seen;
    }
}
