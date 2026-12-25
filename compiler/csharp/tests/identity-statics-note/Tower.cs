using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Tower : SimulatedIdentity
{
    public float range = 3;
    public int inRange;
    public int total;

    // system (Transform transform, mut Tower tower, query (Creep creep) everyCreep): across threads
    [Simulate]
    void Scan()
    {
        inRange = 0;
        foreach (Creep creep in Creep.All)        // foreach (var creep in everyCreep)
            if (Vector3.Distance(creep.at, transform.localPosition) < range) inRange++;
    }

    // system (mut Tower tower, query (with Creep) everyCreep): across threads
    [Simulate]
    void Tally() => total = Creep.All.Count;      // tower.total = CountOfCreep(everyCreep);
}
