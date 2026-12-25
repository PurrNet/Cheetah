using PurrNet.Cheetah;
using UnityEngine;

public class Shield : SimulatedIdentity
{
    public int points;

    void Heal(int amount) { points += amount / 2; }

    protected virtual void OnHit() { points -= 1; }

    // Heard after Health's: the order of the classes' files
    void Mark()
    {
        if (TryGetComponent(out Health health)) // expect: PCS0901
            health.order = health.order * 10 + 2;
    }
}
