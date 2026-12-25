using PurrNet.Cheetah;
using UnityEngine;

// What a looker names. It counts its ticks, and one that is mortal leaves the match at the end of its third tick:
// from the fourth, a reference to it names nothing.
public class Mark : SimulatedIdentity
{
    public int worth = 4;
    public int rank = 2;
    public int age;
    public int touched;
    public bool mortal;

    [Simulate]
    void Tick()
    {
        age += 1;
        if (mortal && age == 3) Destroy(gameObject);
    }
}
