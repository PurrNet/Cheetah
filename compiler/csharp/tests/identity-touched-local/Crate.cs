// What this machine shows of a crate's touches: its [On<T>, Local] handlers run as plain C# on its object, as this
// machine hears the physics' events. There what was touched is Unity's own GameObject, null
// where this machine shows none, and a collider Unity's own Collider; the simulation's [On<T>] handler counts.

using PurrNet.Cheetah;
using UnityEngine;

public class Crate : SimulatedIdentity
{
    public int landings;
    [Local] public int thuds, partings;
    [Local] public float hardest;
    [Local] public GameObject shownOn;
    [Local] public Collider shownCollider, ownCollider;
    [Local] public bool onGround;

    [On<Events.Touched>]
    void OnTouched(Events.Touched t)
    {
        if (!t.trigger) landings += 1;
    }

    [On<Events.Touched>, Local]
    void OnTouchedLocal(Events.Touched t)
    {
        if (t.trigger) return;
        thuds += 1;
        shownOn = t.other;
        shownCollider = t.collider;
        ownCollider = t.thisCollider;
        onGround = t.other != null && t.other.CompareTag("Ground");
    }

    [On<Events.Parted>, Local]
    void OnPartedLocal([Verified] Events.Parted p) => partings += 1; // once the server confirmed the tick

    [On<Events.Hit>, Local]
    void OnHitLocal(Events.Hit h) => hardest = Mathf.Max(hardest, h.speed);
}
