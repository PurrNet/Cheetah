using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

public class Gun : SimulatedIdentity
{
    public GameObject shotPrefab; // Pellet, every object made from which is asked for its Shot
    public GameObject flashPrefab; // Flash: nothing asks what its object is, so any prefab
    public GameObject sleeperPrefab; // Sleeper, a Shot saved off
    public List<GameObject> pool = new List<GameObject>(); // The objects made
    public List<Shot> shots = new List<Shot>();            // ...and their Shots
    public int ticks, returned, seenOn, paired, matched;

    // The pool fills itself: each made, turned off on the line after, and set where it is surely a Shot
    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        for (int i = 0; i < 3; i++)
        {
            var made = Instantiate(shotPrefab);
            made.SetActive(false);
            var shot = made.GetComponent<Shot>();
            if (shot != null) shot.speed = 2 + i;
            pool.Add(made);
            shots.Add(shot);
        }
        // ...and a spare, kept in the lists before it is turned off: its Start held as theirs are
        var spare = Instantiate(shotPrefab);
        var spareShot = spare.GetComponent<Shot>();
        pool.Add(spare);
        shots.Add(spareShot);
        spare.SetActive(false);
    }

    // ...in its fifth tick the first that is off is turned on, and in its eighth every one is turned off, through the
    // list of objects; in its tenth the second is turned on, and in its eleventh it and the third are given back
    // (`Return`, as a pool that hands its objects out takes them back), and the first through its Shot. Then through
    // lambdas, each handed the list's objects: the first that is off found and turned on, those on and those off counted
    // (those off through a step of a chain), those on paired by Zip with their Shots and matched by Join with the
    // objects that are as they are, and every one turned off
    [Simulate] public void OnTick()
    {
        ticks += 1;
        if (ticks == 7) Instantiate(flashPrefab);
        if (ticks == 8)
            for (int i = 0; i < pool.Count; i++) pool[i].SetActive(false); // expect: PCS0938
        if (ticks == 10) pool[1].SetActive(true); // expect: PCS0938
        if (ticks == 11)
        {
            Return(pool[1]);
            Return(pool[2]);
            Return(shots[0].gameObject);
        }
        if (ticks == 12)
        {
            var first = pool.Find(o => !o.activeSelf);
            if (first != null) first.SetActive(true);
        }
        if (ticks == 13) seenOn = pool.Count(o => o.activeSelf) + 10 * pool.Where(o => !o.activeSelf).Count();
        if (ticks == 13) paired = pool.Zip(shots, (o, s) => o.activeSelf && s != null).Count(both => both);
        if (ticks == 13) matched = pool.Join(pool, a => a.activeSelf, b => b.activeSelf, (a, b) => a).Count();
        if (ticks == 14) pool.ForEach(o => o.SetActive(false)); // expect: PCS0938
        // One made from a prefab saved off, and turned on at once: its Start is sent once
        if (ticks == 15)
        {
            var woken = Instantiate(sleeperPrefab);
            woken.SetActive(true);
        }
        if (ticks != 5) return;
        foreach (var shot in shots)
        {
            if (shot.gameObject.activeSelf) continue;
            shot.gameObject.SetActive(true);
            break;
        }
    }

    // A GameObject every caller hands an object the simulation keeps is that object's entity: whether it is on, and
    // turning it off, are the simulation's
    void Return(GameObject obj)
    {
        if (!obj.activeSelf) return;
        obj.SetActive(false); // expect: PCS0938
        returned += 1;
    }
}
