using PurrNet.Cheetah;
using UnityEngine;

public class Rocks : SimulatedIdentity
{
    public int rocks;
    public bool many;

    [Simulate]
    void Count()
    {
        rocks = FindAll<Rock>().Count;
        if (FindAll<Rock>().Count > 3)
            many = true;
    }
}
