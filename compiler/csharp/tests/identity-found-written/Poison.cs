// A field the loop changes on what FindAll<T>() found, read back in the same iteration: what was just written, read
// from the World after the Edit, and not the row's copy from before it (GDScript's find_all had the old value)

using PurrNet.Cheetah;
using UnityEngine;

public class Poison : SimulatedIdentity
{
    public int killed;

    [Simulate]
    void Tick()
    {
        foreach (var e in FindAll<Enemy>())
        {
            e.hp -= 1;
            if (e.hp <= 0) // expect: PCS0907
            {
                e.dead = true;
                killed++;
            }
        }
    }
}
