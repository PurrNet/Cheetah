using PurrNet.Cheetah;
using UnityEngine;

// An Update of a class under which another overrides it: two systems, each waited for under its own name.
public class Walker : SimulatedIdentity
{
    public int steps;

    [Simulate]
    protected virtual void Update()
    {
        steps += 1;
    }
}
