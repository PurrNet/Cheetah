using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

public struct Main : IScene { }

// Properties with a `get` alone that give a node, as a method does, and the script itself as one of the values an
// expression picks between
public partial class Scout : SimulatedIdentity
{
    public int Hp = 10;
    public Scout Near;
    public SimulatedIdentity Any;
    public List<Scout> All = new();

    public Scout First => All.Count > 0 ? All[0] : null;
    public Scout Leader => Near ?? this;
    public SimulatedIdentity Seen => Any ?? this;

    [Simulate]
    void Look()
    {
        Near = First;
        if (First != null) Hp += First.Hp; // expect: PCS0902
        if (Leader != null) Hp++; // expect: PCS0902
        Near = Leader;
        Any = Seen;
        var one = Near ?? this; // expect: PCS0902
        Near = one;
        Near = Hp > 3 ? this : Near;
        Near = Hp switch { 0 => Near, _ => this };
    }
}
