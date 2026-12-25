using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Serialization;

public class Burning : SimulatedIdentity
{
    public int heat = 3;

    // system Burning_Scorch(Burning burning, mut Health health): written where it's used
    [Simulate]
    void Scorch() => GetComponent<Health>().hp -= heat;

    // system Burning_Flare(Burning burning, mut Health health): a parameter is the same binding, and a method of
    // the other identity is called on it
    [Simulate]
    void Flare(Health health)
    {
        health.Hurt(heat);
        if (health.Dead()) RemoveComponent<Burning>();
    }

    // system Burning_Spread(with Burning, with Health): a parameter nothing is read of is the filter.
    // Destroy(this) takes this component off, as Unity's does
    [Simulate]
    void Spread(Health health)
    {
        if (HasComponent<Shielded>()) Destroy(this); // expect: PCS0901
    }

    // void Burning_Cool(mut Burning burning, int by)
    public void Cool(int by) => heat -= by;
}

// ---- transform is the entity's Purr Transform, and Time the tick's clock, with no parameter ----
