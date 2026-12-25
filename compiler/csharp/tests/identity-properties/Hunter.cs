using PurrNet.Cheetah;
using UnityEngine;

// Another identity's properties: through a reference, of its own entity's other component, of each one found
public class Hunter : SimulatedIdentity
{
    public Health target;
    public int age;
    public int seenDead;
    public bool ownAlive;
    [Local] public float shown;

    [Simulate] public void OnTick()
    {
        age += 1;
        ownAlive = GetComponent<Health>().Alive;
        if (target == null) return;
        if (target.IsDead) // expect: PCS0902
        {
            seenDead += 1;
            return;
        }
        if (age == 2) target.Doubled = 2;
        if (age == 4) target.Doubled += 4;
        if (age == 8) target.hp = 0;
    }

    [Simulate]
    void Count(ref Tally tally)
    {
        tally.dead = 0;
        foreach (var health in FindAll<Health>())
        {
            tally.seen += 1;
            if (health.IsDead) tally.dead += 1;
        }
    }

    [View]
    void Show()
    {
        if (target != null) shown = target.Normalized;
    }
}
