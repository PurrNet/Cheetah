using PurrNet.Cheetah;
using UnityEngine;

// On the tree's root: asks what is under its object and above another every tick, and changes the tree on some
public class Probe : SimulatedIdentity
{
    public Part a, leaf, c;
    public Transform b;
    public GameObject twig;
    public int ticks, first, fromA, fromB, fromBAll, every, everyAll, above, aboveAll, nearest, count;

    [Simulate] public void OnTick()
    {
        ticks++;
        first = Number(GetComponentInChildren<Part>());
        fromA = Number(a.GetComponentInChildren<Part>());
        fromB = b != null ? Number(b.GetComponentInChildren<Part>()) : -1;
        fromBAll = b != null ? Number(b.GetComponentInChildren<Part>(true)) : -1;
        every = Digits(GetComponentsInChildren<Part>());
        everyAll = Digits(GetComponentsInChildren<Part>(true));
        above = leaf != null ? Digits(leaf.GetComponentsInParent<Part>()) : -1;
        aboveAll = leaf != null ? Digits(leaf.GetComponentsInParent<Part>(true)) : -1;
        nearest = b != null ? Number(b.GetComponentInParent<Part>(true)) : -1;
        count = GetComponentsInChildren<Part>(true).Length;
        if (ticks == 2) b.gameObject.SetActive(false); // expect: PCS0938
        if (ticks == 3) leaf.gameObject.SetActive(false); // expect: PCS0938
        if (ticks == 4)
            foreach (Transform child in a.transform) // expect: PCS0938
                Destroy(child.gameObject);
        if (ticks == 5)
        {
            Destroy(b.gameObject);
            b = null;
        }
        if (ticks == 6) Instantiate(twig, c.transform); // expect: PCS0938
    }

    static int Number(Part p) => p == null ? 0 : p.n;

    static int Digits(Part[] parts)
    {
        int v = 0;
        foreach (var p in parts) v = v * 10 + p.n; // expect: PCS0938
        return v;
    }
}
