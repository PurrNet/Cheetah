using System;
using Transform = UnityEngine.Transform;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Spawner : SimulatedIdentity
{
    public Round[] rounds;                        // List<Round> rounds;
    public Transform[] waypoints;                 // List<Entity> waypoints;
    public int[] costs = { 10, 20, 30 };          // List<int> costs = [10, 20, 30];
    [Length(4)] public int[] lanes;               // int[4] lanes;   its length said: a fixed array
    int[] sent;                                   // List<int> sent;
    public int index;
    public int gold;
    public Vector3 at;

    // event(EarlySpawned) (mut Spawner spawner)
    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        sent = new int[rounds.Length];            // the list emptied and made that long, each element zero
    }

    // system (mut Spawner spawner, World world): across threads
    [Simulate]
    public void OnTick()
    {
        if (index >= rounds.Length) return;       // spawner.rounds.count
        Round round = rounds[index];
        sent[index] += round.count;               // spawner.sent[spawner.index] += round.count;
        foreach (int cost in costs)               // foreach (int cost in spawner.costs)
            gold += cost;
        if (waypoints.Length > 0)
            at = waypoints[index % waypoints.Length].position; // expect: PCS0938
        lanes[index % lanes.Length]++;
        index++;
    }
}
