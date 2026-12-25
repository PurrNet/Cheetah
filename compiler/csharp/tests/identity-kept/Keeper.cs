using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// Keeps its children in collections as it wakes (a lane of them, and a mark for each, 1, 2 and 3 in Unity's order)
// and reads them back each tick: `total` is the marks of the lane's children, ten for each of the two `spots` the
// Inspector set, and a hundred where the first key of `marks` is the first child; `found` adds the children seen
// each tick. It calls Visit(2) on the first child's Spot, and makes a spark under itself, kept in `rows[0]` after
// the Keeper's own object.
public class Keeper : SimulatedIdentity
{
    public GameObject spark;
    public Transform[] spots;
    public Transform[] Spots => spots;
    public static Dictionary<string, List<Transform>> lanes = new Dictionary<string, List<Transform>>();
    List<List<GameObject>> rows = new List<List<GameObject>>();
    Dictionary<Transform, int> marks = new Dictionary<Transform, int>();
    HashSet<Transform> seen = new HashSet<Transform>();
    public int ticks, found, total, kept;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        lanes["left"] = new List<Transform>();
        for (int i = 0; i < transform.childCount; i++)
        {
            lanes["left"].Add(transform.GetChild(i));
            marks[transform.GetChild(i)] = i + 1;
        }
        rows.Add(new List<GameObject>());
        rows[0].Add(gameObject);
    }

    [Simulate]
    void Tick()
    {
        ticks++;
        total = 0;
        foreach (var held in lanes["left"])
        {
            if (marks.TryGetValue(held, out int mark)) total += mark;
            seen.Add(held);
        }
        foreach (var pair in marks)
            if (seen.Contains(pair.Key)) found++;
        foreach (var spot in Spots)
            total += 10;
        foreach (var key in marks.Keys)
            if (key == transform.GetChild(0)) total += 100;
        transform.GetChild(0).GetComponent<Spot>().Visit(2); // expect: PCS0938
        var made = Instantiate(spark, transform);
        if (made != null) rows[0].Add(made);
        kept = rows[0].Count;
    }
}
