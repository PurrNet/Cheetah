using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// Scenes by paths worked out as the game runs: kept in a local, from a method, one of two, and made in one line. Each may be
// any scene the addon finds, so its value says no class, and what is made of it is asked for by its own
public partial class Maker : SimulatedIdentity
{
    [Export] public PackedScene Usual;
    public string Id = "sword";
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
        var scene = GD.Load<PackedScene>($"res://items/{Id}.tscn");
        if (scene != null)
        {
            var item = scene.Instantiate<Item>();
            item.Damage = 9;
            AddChild(item);
        }
        AddChild(GD.Load<PackedScene>("res://items/" + Id + ".tscn").Instantiate<Bow>());
        AddSibling(Find("bow").Instantiate<Item>());
        var picked = Id == "" ? Usual : ResourceLoader.Load<PackedScene>("res://items/" + Id + ".tscn");
        AddSibling(picked.Instantiate<Item>());
    }

    PackedScene Find(string id) => GD.Load<PackedScene>("res://items/" + id + ".tscn");
}
