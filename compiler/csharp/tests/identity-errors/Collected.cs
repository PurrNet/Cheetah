using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Sack
{
    public int gold;
    public List<string> notes = new List<string>();
}

// What plain C# changes through a method is a change as an assignment is: `items.Add(3)` as `items[0] = 3`
public class Collected : SimulatedIdentity
{
    public List<int> items = new List<int>();
    public Dictionary<int, int> prices = new Dictionary<int, int>();
    public Sack sack = new Sack();
    public Vector3 aim;

    [Simulate]
    void Tick()
    {
        items.Add(1);
        sack.gold++;
        aim.Normalize();
    }

    void Fill()
    {
        items.Add(3); // expect: PCS0506
        items?.Clear(); // expect: PCS0506
        prices.Remove(2); // expect: PCS0506
        prices[2] = 3; // expect: PCS0506
        sack.gold = 3; // expect: PCS0506
        sack.notes.Add("full"); // expect: PCS0506
        aim.Normalize(); // expect: PCS0506
    }

    // Read, or changed on a copy
    void Update()
    {
        var mine = new List<int>(items);
        mine.Add(items.Count);
        mine.Sort();
        if (items.Contains(2) && prices.TryGetValue(2, out int price))
            mine.Add(price + sack.gold);
        Vector3 toward = aim;
        toward.Normalize();
    }
}
