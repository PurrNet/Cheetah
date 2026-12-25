using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Shield : SimulatedIdentity
{
    public int left = 3;
    public int capacity;

    // Changes its fields, and gives a value
    public int Take(int by)
    {
        left -= by;
        return left;
    }

    // Changes its fields from what they were
    public void Wear(int by)
    {
        left -= by;
    }

    // Sets its field to what it is handed: made with the object where it is called on the lines after its Spawn
    public void Arm(int to) => left = to;
}
