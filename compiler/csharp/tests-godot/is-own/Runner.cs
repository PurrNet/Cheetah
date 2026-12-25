using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

// `is` and `as` where no class of the game is under another, as Unity's C# has them (tests/identity-is-own)
public partial class Runner : SimulatedIdentity
{
    public Runner target;
    public List<Runner> near = new();
    public int hp = 10;
    public int seen;

    [Simulate]
    void Named()
    {
        if (target is Runner other && other.hp > 3) other.hp -= 1; // expect: PCS0902 PCS0906
    }

    [Simulate]
    void GuardNot()
    {
        if (target is not Runner other) return;
        other.hp -= 1; // expect: PCS0906
    }

    [Simulate]
    void Any()
    {
        if (target is { } other) seen += other.hp; // expect: PCS0902
    }

    [Simulate]
    void Rows()
    {
        foreach (var each in near)
        {
            if (each is not Runner other) continue;
            other.hp -= 1; // expect: PCS0906
        }
    }
}
