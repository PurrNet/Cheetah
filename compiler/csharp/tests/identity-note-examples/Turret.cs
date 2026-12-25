using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Turret : SimulatedIdentity
{
    public Health target;                         // set in the Inspector, or by code
    public int power;
    public float reach;

    // system (Turret turret, mut World world): across threads, what its entities change of Health changed after them
    [Simulate]
    void Shoot()
    {
        if (target == null) return;
        target.value -= (int)(power * Mathf.Sqrt(reach));
    }

    // system (Turret turret, mut World world): on one thread, the change being most of what an entity does
    [Simulate]
    void Graze()
    {
        if (target == null) return;
        target.value -= 1;
    }
}
