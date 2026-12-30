using PurrNet.Cheetah;
using UnityEngine;

// The one that is there, or a new one: each way to write it, on an object of its own
public class Keeper : SimulatedIdentity
{
    public int way;
    Shield kept;

    [Simulate]
    void Either()
    {
        if (way != 1) return;
        var shield = GetComponent<Shield>() ?? gameObject.AddComponent<Shield>();
        shield.power++;
    }

    [Simulate]
    void Given()
    {
        if (way != 2) return;
        var shield = GetComponent<Shield>();
        if (shield == null) shield = gameObject.AddComponent<Shield>();
        shield.power++;
    }

    [Simulate]
    void Tried()
    {
        if (way != 3) return;
        if (!TryGetComponent(out Shield shield)) shield = gameObject.AddComponent<Shield>();
        shield.power++;
    }

    [Simulate]
    void TriedBefore()
    {
        if (way != 4) return;
        Shield shield;
        if (!TryGetComponent(out shield)) shield = gameObject.AddComponent<Shield>();
        shield.power++;
    }

    [Simulate]
    void TriedField()
    {
        if (way != 5) return;
        if (!TryGetComponent(out kept)) kept = gameObject.AddComponent<Shield>();
        kept.power++;
    }

    [Simulate]
    void Kept()
    {
        if (way != 6) return;
        if (kept == null) kept = gameObject.AddComponent<Shield>();
        kept.power++;
    }

    [Simulate]
    void Asked()
    {
        if (way != 7) return;
        if (!HasComponent<Shield>()) gameObject.AddComponent<Shield>();
        GetComponent<Shield>().power++; // expect: PCS0906
    }

    Shield Mine => GetComponent<Shield>() ?? gameObject.AddComponent<Shield>();

    [Simulate]
    void Property()
    {
        if (way != 8) return;
        Mine.power++;
    }

    void Ensure()
    {
        if (!HasComponent<Shield>()) gameObject.AddComponent<Shield>();
    }

    void Raise() => GetComponent<Shield>().power++; // expect: PCS0906

    [Simulate]
    void ByMethods()
    {
        if (way != 9) return;
        Ensure();
        Raise();
    }

    // The first tick adds it, the ones after raise it
    [Simulate]
    void OneOrTheOther()
    {
        if (way != 10) return;
        if (HasComponent<Shield>()) GetComponent<Shield>().power++;
        else gameObject.AddComponent<Shield>();
    }
}
