using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// Every scene of the project with a class at its root: picked by a number, looped over, counted, handed on and kept in a field
public partial class Maker : SimulatedIdentity
{
    public List<PackedScene> Stock = new();
    public int Count;
    public bool Done;

    [On<Events.EarlySpawned>, With<Main>]
    static void Init(Events.EarlySpawned e)
    {
        Spawn(new Maker());
    }

    [Simulate]
    void Make()
    {
        if (Done) return;
        Done = true;
        Count = Match.Scenes<Bow>().Count;
        var all = Scenes<Item>();
        if (all.Count > 0)
            AddChild(all[GD.RandRange(0, all.Count - 1)].Instantiate<Item>());
        AddChild(Match.Scenes<Bow>()[0].Instantiate<Bow>());
        foreach (var scene in Match.Scenes<Item>())
            AddSibling(scene.Instantiate<Item>());
        Stock = Match.Scenes<Item>();
        AddSibling(Stock[0].Instantiate<Item>());
        AddSibling(First(Match.Scenes<Item>()).Instantiate<Item>());
        var last = Stock[^1];
        AddSibling(last.Instantiate<Item>());
        for (int i = 0; i < Stock.Count; i++)
            if (Stock[i] == last) Count += i;
    }

    static PackedScene First(List<PackedScene> scenes) => scenes[0];
}
