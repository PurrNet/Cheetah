using PurrNet.Cheetah;
using UnityEngine;

// In a field, as an argument, as what a method gives, and at once
public class Holder : SimulatedIdentity
{
    public Shield kept;
    public int ticks, seen, high, above, taken, given, direct, maybe, after;

    [Simulate]
    void Holds()
    {
        ticks++;
        if (ticks == 3) after = kept.power; // expect: PCS0938
        if (ticks > 1) return;
        kept = gameObject.AddComponent<Shield>();
        kept.power = 9; // expect: PCS0906
        seen = kept.power;

        var tower = gameObject.AddComponent<Tower>(); // A Tower is a Shield
        tower.height++; // expect: PCS0906
        tower.power = 6;
        high = GetComponent<Tower>().height;
        above = GetComponent<Shield>().power;

        Take(gameObject.AddComponent<Shield>(), 5);
        taken = GetComponent<Shield>().power;
        Give().power = 3;
        given = GetComponent<Shield>().power;
        gameObject.AddComponent<Shield>().power = 8;
        direct = GetComponent<Shield>().power;
        gameObject.AddComponent<Shield>()?.Boost(4);
        maybe = kept.power;
    }

    void Take(Shield shield, int by) => shield.power += by;

    Shield Give() => gameObject.AddComponent<Shield>();
}
