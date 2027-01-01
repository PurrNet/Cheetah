using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

namespace Game;

// Reads the values of a Resource, says which it holds, and keeps and sends them
public partial class Fighter : SimulatedIdentity
{
    [Export] public WeaponData Weapon;
    [Export] public WeaponData[] Shop;
    public List<WeaponData> Owned = new();
    public int Hurt;
    public float Reach;
    public string Shown = "";

    [Simulate]
    void Step()
    {
        if (Weapon == null) return;
        Hurt += Weapon.Damage + Weapon.DamageAt(1);
        Reach = Weapon.Range + Weapon.Muzzle.X;
        Shown = Weapon.Title;
        if (Weapon.Strong && Weapon.Rarity == Rarity.Rare) Hurt++;
        foreach (var one in Shop)
            if (one != null && !Owned.Contains(one)) Owned.Add(one);
        var next = Weapon.Next;
        if (next != null) Weapon = next;
    }

    [Command, WithOwnership]
    void Pick(WeaponData choice)
    {
        if (Owned.Contains(choice)) Weapon = choice;
    }
}
