using Godot;
using PurrNet.Cheetah;

namespace Game;

public partial class Shot : SimulatedIdentity
{
    static readonly WeaponData Plain = GD.Load<WeaponData>("res://weapons/plain.tres");
    public WeaponData From;
    public int Odd;
    public string Id = "bow";

    [Simulate]
    void Fire()
    {
        if (From == null || From.Shot == null) return;
        var made = From.Shot.Instantiate<Shot>();
        AddChild(made);
        made.From = From;
        if (GD.Load<WeaponData>("res://weapons/sword.tres") == From) Odd++;
        From = GD.Load<WeaponData>($"res://weapons/{Id}.tres");
        if (From == Plain) Odd = Plain.Damage;
        if ((WeaponData)GD.Load("res://weapons/bow-2.tres") == From || From == GD.Load("res://weapons/sword.tres") as WeaponData) Odd++;
    }

    [View]
    void Show()
    {
        GD.Print(From?.Title, From?.Icon);
    }
}
