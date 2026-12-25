using PurrNet.Cheetah;
using UnityEngine;

// Another component of a tower's entity. It loses one each tick.
public class Health : SimulatedIdentity
{
    public int hp = 5;

    [Simulate]
    void Wear() => hp -= 1;
}
