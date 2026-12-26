using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public partial class Keeper : SimulatedIdentity
{
    public GameObject first, second;
    public GameObject held;             // Only ever set and compared
    public Transform marked;
    public Row row;
    public List<GameObject> all;
    public GameObject shot;             // What it holds, a spawn or an effect, is the Inspector's to say
    public int ticks, on;
    public float reach;

    [Simulate]
    void Tick()
    {
        ticks += 1;
        if (first.activeSelf) on += 1;
        if (ticks == 1) held = first;
        if (ticks == 2) (ticks > 1 ? second : first).SetActive(false); // expect: PCS0938
        if (ticks == 3) held = marked.gameObject;
        if (ticks == 4) { var it = held; it.SetActive(false); } // expect: PCS0938
        if (ticks == 5) row.shown.SetActive(false); // expect: PCS0938
        if (ticks == 6) Nearest().SetActive(!Nearest().activeSelf); // expect: PCS0938
        if (ticks == 7) held = null;
        if (ticks == 8) Move();
        if (ticks == 9) Last();
        if (ticks == 10 && shot != null) Fire();
    }

    // The one nearest the start, whether or not it is on
    GameObject Nearest()
    {
        GameObject best = null;
        float least = 100;
        foreach (var each in all)
        {
            float far = each.transform.position.x; // expect: PCS0938
            if (far >= least) continue;
            least = far;
            best = each;
        }
        return best;
    }

    // One found, kept in a field and turned
    void Last()
    {
        GameObject last = null;
        foreach (var each in all) last = each;
        held = last;
        last.SetActive(true); // expect: PCS0938
    }

    void Move()
    {
        var place = first.transform;
        place.position = new Vector3(1, 2, 3); // expect: PCS0903 PCS0938
        reach = row.at.position.x; // expect: PCS0938
    }

    void Fire()
    {
        var made = Instantiate(shot, transform.position, Quaternion.identity); // expect: PCS0924
        made.transform.localScale = Vector3.one * 2;
        Destroy(made, 1f);
    }
}
