using PurrNet.Cheetah;
using UnityEngine;

// A struct of the game's own, added with its values
public class Tank : SimulatedIdentity
{
    public int ticks, filled, tried, spare, refilled;
    public bool has;

    [Simulate]
    void Fills()
    {
        if (ticks++ > 0) return;
        AddComponent(new Fuel { left = 7 });
        filled = GetComponent<Fuel>().left;
        has = HasComponent<Fuel>();
        if (TryGetComponent(out Fuel fuel)) fuel.Burn(2);
        tried = GetComponent<Fuel>().left;
        AddComponent<Spare>();
        spare = GetComponent<Spare>().left;
        var taken = GetComponent<Fuel>();
        taken.left += 10;
        AddComponent(taken);
        refilled = GetComponent<Fuel>().left;
    }
}
