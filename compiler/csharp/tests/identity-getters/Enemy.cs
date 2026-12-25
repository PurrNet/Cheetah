using PurrNet.Cheetah;
using UnityEngine;

// What a tower aims at. One that is mortal leaves the match at the end of its third tick.
public class Enemy : SimulatedIdentity
{
    public int worth = 3;
    public int age;
    public bool mortal;

    [Simulate]
    void Tick()
    {
        age += 1;
        if (mortal && age == 3) Destroy(gameObject);
    }
}
