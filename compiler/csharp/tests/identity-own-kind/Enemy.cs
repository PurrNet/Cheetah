using System.Collections;
using System.Linq;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// Counts the enemies there are, itself among them
public class Enemy : SimulatedIdentity
{
    public int hp = 10, left, seen, order;
    public bool any, last;
    public Enemy first;

    [Simulate] public void OnTick()
    {
        left = FindAll<Enemy>().Count();
        any = FindAll<Enemy>().Any();
        first = FindAll<Enemy>().FirstOrDefault();
        order = FindAll<Enemy>().Where(e => e.hp > 0).Count();
        Hurt(1);
    }

    // The last enemy standing
    public void Hurt(int by)
    {
        hp -= by;
        if (hp <= 0)
        {
            if (FindAll<Enemy>().Count() == 1) last = true;
            Destroy(gameObject);
        }
    }

    [Command]
    public void Look([Sender] PlayerID sender = default)
    {
        seen = FindAll<Enemy>().Count();
    }

    [On<Events.Spawned>] IEnumerator OnSpawned()
    {
        yield return new WaitForSeconds(0.1f);
        seen = FindAll<Enemy>().Count();
    }
}
