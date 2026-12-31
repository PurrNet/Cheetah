using Godot;

namespace Game;

public enum Rarity { Common, Rare }

// A Resource of the game's: each of its .tres files is a row of the build's data, which simulated code reads
[GlobalClass]
public partial class WeaponData : Resource
{
    [Export] public int Damage = 3;
    [Export] public float Range { get; set; } = 1.5f;
    [Export] public string Title { get; set; } = "";
    [Export] public Rarity Rarity;
    [Export] public Vector3 Muzzle;
    [Export] public int[] Upgrades = { 1, 2 };
    [Export] public WeaponData Next { get; set; }
    [Export] public PackedScene Shot; // Made by simulated code
    [Export] public Texture2D Icon; // Godot's own: no row holds it, and plain C# reads it
    public int Seen;                // Not saved with the file

    public int DamageAt(int level) => level < Upgrades.Length ? Damage + Upgrades[level] : Damage;
    public bool Strong => Damage > 5;
}
