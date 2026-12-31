using System.Collections.Generic;
using System.Linq;
using Godot;
using PurrNet.Cheetah;

namespace Game;

// A field of the root's class holds a file of any class under it, and code asks which
public partial class Fighter : SimulatedIdentity
{
    [Export] public Weapon Held;
    [Export] public Sword Spare;
    [Export] public Weapon[] Rack;
    public List<Weapon> Owned = new();
    public int Hurt;
    public int Swords;
    public float Far;
    public string Shown = "";

    [Simulate]
    void Step()
    {
        if (Held == null) return;
        Hurt += Held.Hit(2) + Held.Twice(1);
        Far = Held.Reach();
        Shown = Held.Label;
        if (Held is Sword sword) Hurt += sword.Edge;
        if (Held is not Bow) Hurt++;
        if (Held is Greatsword { Length: > 2f }) Hurt++;
        var bow = Held as Bow;
        if (bow != null) Hurt += bow.Edge;
        if (Held is Sword) Spare = (Sword)Held;
        Held = Spare;
        if (Spare is Weapon) Hurt += Spare.Hit(1) + Spare.Damage;
        switch (Held)
        {
            case Greatsword great: Far += great.Length; break;
            case Sword plain: Hurt += plain.Edge; break;
        }
        Swords = Rack.OfType<Sword>().Count();
        Owned.Add(Spare);
        Held = GD.Load<Sword>("res://weapons/sword.tres");
        Spare = GD.Load<Sword>($"res://weapons/{Shown}.tres");
        Held = GD.Load<Weapon>($"res://weapons/{Shown}.tres");
    }

    [Command, WithOwnership]
    void Pick(Sword choice) => Spare = choice;
}
