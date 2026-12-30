using PurrNet.Cheetah;
using UnityEngine;

// Its own object's, by a local and by GetComponent
public class User : SimulatedIdentity
{
    public int ticks, before, made, changed, doubled, there, found, later;

    [Simulate]
    void Uses()
    {
        if (ticks++ > 0) return;
        before = HasComponent<Shield>() ? 1 : 0;
        var shield = gameObject.AddComponent<Shield>();
        made = shield.power;
        shield.power = 7; // expect: PCS0906
        shield.Boost(3);
        changed = shield.power;
        doubled = shield.Doubled();
        if (shield != null && shield.Up) there += 1;
        if (GetComponent<Shield>() != null) there += 10;
        if (HasComponent<Shield>()) there += 100;
        if (TryGetComponent(out Shield one)) found = one.power;
        GetComponent<Shield>().power++; // expect: PCS0906
        later = Power();
    }

    int Power() => GetComponent<Shield>().power;

    // It only reads what it added: it stays on threads
    [Simulate]
    void Reads()
    {
        if (ticks != 3) return;
        AddComponent(new Tower { height = 5 });
        found += GetComponent<Tower>().height;
    }
}
