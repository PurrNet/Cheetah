using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public partial class Depot : SimulatedIdentity
{
    public GameObject crate; // The pool's: each made, turned off on the line after and kept, a spawn alone
    public GameObject lamp;  // Made and turned off, kept by nothing: the turn is the entity's, so a spawn alone too
    public GameObject puff;  // Made and destroyed after a time: the Inspector's to decide
    public List<GameObject> pool = new List<GameObject>();
    public int ticks, puffs;

    // The pool fills itself, and the lamp is made off
    [On<Events.Spawned>]
    void Start()
    {
        for (int i = 0; i < 2; i++)
        {
            var made = Instantiate(crate);
            made.SetActive(false);
            pool.Add(made);
        }
        var off = Instantiate(lamp, transform.position, Quaternion.identity);
        off.SetActive(false);
    }

    // ...the first crate is turned on in the fourth tick, and every third a puff is made where the Depot is
    [Simulate]
    void Tick()
    {
        ticks += 1;
        if (ticks == 4) pool[0].SetActive(true); // expect: PCS0938
        if (ticks % 3 != 0 || puff == null) return;
        puffs += 1;
        var fx = Instantiate(puff, transform.position, Quaternion.identity); // expect: PCS0924
        Destroy(fx, 0.2f);
    }
}
