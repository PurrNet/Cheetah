using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Health : SimulatedIdentity
{
    [Default(100)] public int value;

    // system (mut Health health, without Poisoned)
    [Simulate]
    void Regenerate()
    {
        if (HasComponent<Poisoned>()) return;
        value = Mathf.Min(value + 1, 100);
    }

    // event(Hit hit) (mut Health health)
    [On<Hit>]
    void Hurt(Hit hit)
    {
        value -= hit.damage;
        if (value <= 0) Destroy(entity);
    }
}
