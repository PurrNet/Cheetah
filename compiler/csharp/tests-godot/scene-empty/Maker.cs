using System.Collections.Generic;
using System.Linq;
using Godot;
using PurrNet.Cheetah;

namespace Game;

// A field each: what the build says of an empty one is in the manifest ("needed": code makes what it has, and never asks
// if it has one), with the line that makes it
public partial class Maker : SimulatedIdentity
{
    [Export] public PackedScene Needed, Handed, Picked, Kept, Listed, Returned, Second;
    [Export] public PackedScene Asked, Maybe, Usual, AskedLater, Compared, AskedReturned;
    [Export] public PackedScene[] ByIndex = [], Looped = [], Counted = [], AnyOf = [], CountOf = [], Measured = [];
    public Dictionary<string, PackedScene> Pairs = new(), Tried = new();
    public int Seen;

    [Simulate]
    void Tick()
    {
        AddChild(Needed.Instantiate<Unit>());
        Make(Handed);
        Make(Seen > 3 ? Picked : Needed);
        var kept = Kept;
        AddChild(kept.Instantiate<Unit>());
        var all = new List<PackedScene>();
        all.Add(Listed);
        AddChild(all[0].Instantiate<Unit>());
        AddChild(Give().Instantiate<Unit>());

        if (Asked != null)
            Make(Asked);
        Make(Maybe ?? Usual);
        MakeIfAny(AskedLater);
        if (Compared == Needed)
            Seen++;
        if (GiveAny() is PackedScene any)
            AddChild(any.Instantiate<Unit>());

        AddChild(ByIndex[Seen % 2].Instantiate<Unit>());
        foreach (var one in Looped)
            AddChild(one.Instantiate<Unit>());
        if (Counted.Length > 0)
            AddChild(Counted[0].Instantiate<Unit>());
        foreach (var pair in Pairs)
            AddChild(pair.Value.Instantiate<Unit>());
        if (Tried.TryGetValue("boss", out var boss))
            AddChild(boss.Instantiate<Unit>());
    }

    [Simulate]
    void More()
    {
        var unit = Needed.Instantiate<Unit>();
        AddChild(unit);
        unit = Second.Instantiate<Unit>();
        AddChild(unit);
        if (AnyOf.Any())
            AddChild(AnyOf[0].Instantiate<Unit>());
        if (CountOf.Count() > 0)
            AddChild(CountOf[0].Instantiate<Unit>());
        int length = Measured.Length;
        if (length > 0)
            AddChild(Measured[length - 1].Instantiate<Unit>());
    }

    void Make(PackedScene scene) => AddChild(scene.Instantiate<Unit>());

    void MakeIfAny(PackedScene scene)
    {
        if (scene == null)
            return;
        AddChild(scene.Instantiate<Unit>());
    }

    PackedScene Give() => Returned;

    PackedScene GiveAny() => AskedReturned;
}
