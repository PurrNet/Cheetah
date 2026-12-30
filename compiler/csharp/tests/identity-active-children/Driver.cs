using PurrNet.Cheetah;
using UnityEngine;

// On the tree's root: one change of the tree a tick, and what it asks of the objects before it. The objects are held
// as their Transforms, each the entity it is of
public class Driver : SimulatedIdentity
{
    public Transform a, a1, a2, a22, b, c, d, d1, e, e1, f, f1, g, g1, h;
    public GameObject crate, sleeper, made;
    public int ticks;
    public bool a1Here, a1Self, a22Here, a22Self, cHere;

    [Simulate] public void OnTick()
    {
        ticks++;
        a1Here = a1.gameObject.activeInHierarchy;
        a1Self = a1.gameObject.activeSelf;
        a22Here = a22.gameObject.activeInHierarchy;
        a22Self = a22.gameObject.activeSelf;
        cHere = c.gameObject.activeInHierarchy;
        // A off, and A1 under it; A2 is off by itself, and what is under it stays as it is
        if (ticks == 2) a.gameObject.SetActive(false); // expect: PCS0938
        if (ticks == 3) a.gameObject.SetActive(true);
        // B, saved off and never woken, and B1 under it, wake and start
        if (ticks == 4) b.gameObject.SetActive(true); // expect: PCS0938
        // C under A2, which is off, and back out from under it
        if (ticks == 5) c.SetParent(a2); // expect: PCS0938
        if (ticks == 6) c.SetParent(null);
        // A turn and a change of parent in one tick, in each order
        if (ticks == 7)
        {
            d.gameObject.SetActive(false); // expect: PCS0938
            d1.SetParent(transform); // expect: PCS0938
        }
        if (ticks == 8)
        {
            e1.SetParent(transform); // expect: PCS0938
            e.gameObject.SetActive(false); // expect: PCS0938
        }
        // ...and a turn and a destroy of a child
        if (ticks == 9)
        {
            f.gameObject.SetActive(false); // expect: PCS0938
            Destroy(f1.gameObject); // expect: PCS0938
        }
        if (ticks == 10)
        {
            Destroy(g1.gameObject); // expect: PCS0938
            g.gameObject.SetActive(false); // expect: PCS0938
        }
        // Off and on again in one tick
        if (ticks == 11)
        {
            h.gameObject.SetActive(false); // expect: PCS0938
            h.gameObject.SetActive(true);
        }
        // A crate made off at once, with its lid, and turned on
        if (ticks == 12)
        {
            var box = Instantiate(crate);
            box.SetActive(false);
            made = box;
        }
        if (ticks == 13 && made != null) made.SetActive(true);
        // A22 on by itself under A2, which is off: still off, and not woken until A2 is on
        if (ticks == 14) a22.gameObject.SetActive(true); // expect: PCS0938
        if (ticks == 15) a2.gameObject.SetActive(true); // expect: PCS0938
        // Made from a prefab saved off and turned on at once, alone and under this object: each starts once
        if (ticks == 16)
        {
            var woken = Instantiate(sleeper);
            woken.SetActive(true);
        }
        if (ticks == 17) Instantiate(sleeper, transform).SetActive(true);
        // ...and one saved on, off and on again
        if (ticks == 18)
        {
            var box = Instantiate(crate);
            box.SetActive(false);
            box.SetActive(true);
        }
    }
}
