using PurrNet.Cheetah;
using UnityEngine;

// Each tick a crate says what is above it, by every way there is to ask
public class Crate : SimulatedIdentity
{
    public int n;
    public Crate other;
    public bool alone, held, own, together, siblings, over;
    public int beside, carrier;
    public float height;
    public Transform home;

    [Simulate] public void OnTick()
    {
        if (other == null) return; // expect: PCS0902
        alone = transform.parent == null;
        held = transform.parent;
        own = transform.root == transform;
        together = transform.root == other.transform.root;
        siblings = transform.parent == other.transform.parent;
        over = other.transform.IsChildOf(transform.root);
        home = transform.parent;
        beside = transform.parent != null ? transform.parent.childCount : 0;
        height = transform.parent != null ? transform.parent.position.y : 0f;
        var above = transform.parent;
        carrier = above != null && above.TryGetComponent(out Crate crate) ? crate.n : 0; // expect: PCS0902
    }
}
