using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// Counts a class it is no part of, and its own
public class Boss : SimulatedIdentity
{
    public int enemies, bosses;

    [Simulate] public void OnTick()
    {
        int boss = FindAll<Boss>().Count();
        enemies = FindAll<Enemy>().Count();
        bosses = boss;
    }
}
