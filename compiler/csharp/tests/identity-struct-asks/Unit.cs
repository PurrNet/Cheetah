using PurrNet.Cheetah;
using UnityEngine;

// Asks each tick about itself and about the other, and changes the other alone.
public class Unit : SimulatedIdentity
{
    public Transform other;
    public int ticks;
    public bool mine, others;
    public bool foe, foes;
    public int layer;
    public Probe probe = new Probe { layer = 8 };

    [Simulate]
    void Tick()
    {
        if (other == null)
            return;
        ticks++;
        mine = probe.OnLayer(transform);
        others = probe.OnLayer(other);
        foe = probe.Foe(gameObject);
        foes = probe.Foe(other.gameObject);
        layer = Checks.Layer(other);
        if (ticks == 1) probe.Lift(other.gameObject);
        if (ticks == 3) probe.Mark(other.gameObject);
        if (ticks == 5) Checks.Promote(other.gameObject);
    }
}
