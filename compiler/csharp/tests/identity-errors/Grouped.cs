using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// `GroupBy` over a kept list of GameObjects is not lowered: refused as what plain C#
// answers
public class Grouped : SimulatedIdentity
{
    public GameObject prefab;
    public List<GameObject> pool = new List<GameObject>();
    public int groups;

    [Simulate]
    void Fill()
    {
        if (pool.Count < 3) pool.Add(Instantiate(prefab));
        groups = pool.GroupBy(o => o.activeSelf).Count(); // expect: PCS0542
    }
}
