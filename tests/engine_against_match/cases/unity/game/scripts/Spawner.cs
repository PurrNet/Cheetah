using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// Makes one each half second, no more than three at once, and counts those there are
public class Spawner : SimulatedIdentity
{
    public Health prefab;
    public int made, alive;
    public List<Health> all = new List<Health>();

    [On<Events.Spawned>]
    void Begin() { InvokeRepeating(nameof(Make), 0.1f, 0.3f); }

    void Make()
    {
        if (all.Count >= 3) return;
        Health one = Instantiate(prefab, transform.position + Vector3.right * made, Quaternion.identity, transform);
        all.Add(one);
        made++;
    }

    [Simulate]
    void FixedUpdate()
    {
        for (int i = all.Count - 1; i >= 0; i--)
        {
            all[i].Hurt(1);
            if (all[i].hp == 0) { Destroy(all[i].gameObject); all.RemoveAt(i); }
        }
        alive = transform.childCount;
    }
}
