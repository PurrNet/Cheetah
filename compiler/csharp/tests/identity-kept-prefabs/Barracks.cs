using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using Transform = UnityEngine.Transform;

// What a barracks can train, as its developer lists it in the Inspector: a class of the game's own data, which the
// simulation keeps as a value. Its `prefab` is handed to Instantiate below, so it holds a prefab; `at` is an object of
// the scene, an entity
[Serializable]
public class BuildOption
{
    public Unit prefab;
    public Transform at;
    public int cost;
}

// ...and a class that holds one
[Serializable]
public class Tier
{
    public BuildOption best;
    public int level;
}

public class Barracks : SimulatedIdentity
{
    public BuildOption[] options;       // List<BuildOption>
    public BuildOption first;
    public List<Tier> tiers;
    public Unit[] unitPrefabs;          // List<Prefab<Unit>>: an array of prefabs is a list of them
    public GameObject[] cratePrefabs;   // List<Prefab>
    public int gold = 100;
    public int next;
    public Unit last;

    // The corpus's RTS/Barracks.cs: what is trained is picked from the options, paid for and made
    [Simulate]
    void Train()
    {
        if (options.Length == 0) return;
        BuildOption current = options[next % options.Length];
        if (gold < current.cost) return;
        gold -= current.cost;
        var unit = Instantiate(current.prefab, current.at.position, Quaternion.identity); // expect: PCS0938
        unit.health = 20;
        unit.from = this;
        last = unit;
        next++;
    }

    // From an array by a number and in a loop, from a data class's own field and from one inside another
    [Simulate]
    void Extra()
    {
        if (unitPrefabs.Length > 0)
            Instantiate(unitPrefabs[next % unitPrefabs.Length]);
        foreach (GameObject crate in cratePrefabs)
            Instantiate(crate, transform.position, Quaternion.identity);
        if (first.prefab != null)
            Instantiate(first.prefab);
        foreach (Tier tier in tiers)
            if (tier.level > 1) Make(tier.best);
    }

    // A local that names the array, a method handed the data, and the prefab a method picks
    [Simulate]
    void More()
    {
        Unit[] pool = unitPrefabs;
        if (pool.Length > 1)
            Instantiate(pool[1], transform);
        var picked = Cheapest();
        if (picked != null)
            Instantiate(picked);
        // An array of prefabs made here is the method's own
        if (unitPrefabs.Length > 0)
        {
            Unit[] pair = { unitPrefabs[0], first.prefab };
            Instantiate(pair[next % 2]);
        }
    }

    void Make(BuildOption option) => Instantiate(option.prefab, transform.position, Quaternion.identity);

    Unit Cheapest()
    {
        Unit found = null;
        int least = int.MaxValue;
        foreach (BuildOption option in options)
        {
            if (option.cost >= least) continue;
            least = option.cost;
            found = option.prefab;
        }
        return found;
    }
}
