using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// A field of the root's class holds an asset of any class under it, and code asks which
public class Fighter : SimulatedIdentity
{
    public Weapon held;
    public Sword spare;
    public Weapon[] rack;
    public List<Weapon> owned = new();
    public int hurt;
    public int swords;
    public float far;
    public string shown = "";

    [Simulate]
    void Step()
    {
        if (held == null) return;
        hurt += held.Hit(2) + held.Twice(1) + held.Cost;
        far = held.Reach();
        shown = held.Label + held.name;
        held.Land(this, 2);
        if (held is Sword sword) hurt += sword.edge;
        if (held is not Bow) hurt++;
        if (held is Greatsword { length: > 2f }) hurt++;
        var bow = held as Bow;
        if (bow != null) { hurt += bow.edge; shown = bow.name; }
        if (held is Sword) spare = (Sword)held;
        if (bow && bow.arrow) Instantiate(bow.arrow);
        held = held.Next ? held.Next : spare;
        switch (held)
        {
            case Greatsword great: far += great.length; break;
            case Sword plain: hurt += plain.edge; break;
        }
        swords = rack.OfType<Sword>().Count();
        owned.Add(spare);
    }

    [Command, WithOwnership]
    public void Pick(Sword choice) => spare = choice;
}
