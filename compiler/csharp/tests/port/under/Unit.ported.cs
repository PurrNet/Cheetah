using PurrNet.Cheetah;
using UnityEngine;

// What every unit has: health, and an age it counts each frame.
public class Unit : SimulatedIdentity
{
    public int health = 10;
    public int age;

    [Simulate]
    protected virtual void Update()
    {
        age += 1;
    }
}
