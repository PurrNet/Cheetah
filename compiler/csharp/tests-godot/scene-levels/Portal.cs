using Godot;
using System.Collections.Generic;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Portals", tickRate = 60)]

public struct Main : IScene { }

// The scene to change to as a value: each node's own from the Inspector, one of a list, one the code picks or keeps for later, and
// one it instantiates too, which the manifest says of each field and path
public partial class Portal : SimulatedIdentity
{
    [Export] public PackedScene NextLevel;
    [Export] public PackedScene[] Levels;
    [Export] public List<PackedScene> More;
    [Export] public PackedScene Both;
    [Export] public PackedScene Spare;
    [Export] public Portal Other;
    static readonly PackedScene Home = GD.Load<PackedScene>("res://home.tscn");
    static readonly PackedScene Bonus = GD.Load<PackedScene>("res://bonus.tscn");
    static readonly PackedScene Arena = GD.Load<PackedScene>("res://arena.tscn");
    public PackedScene Queued;
    public int Index;
    public bool Won;

    [Command]
    public void Go([Sender] PlayerID sender = default) => GetTree().ChangeSceneToPacked(NextLevel);

    [Command]
    public void Pick(int i, [Sender] PlayerID sender = default)
    {
        if (i < 0 || i >= Levels.Length) return;
        GetTree().ChangeSceneToPacked(Levels[i]);
    }

    [Simulate]
    void Tick()
    {
        if (Won) GetTree().ChangeSceneToPacked(Won && Index > 2 ? Bonus : NextLevel);
        if (Index > 4 && Spare != null) GetTree().ChangeSceneToPacked(Spare);
        if (Index > 5) GetTree().ChangeSceneToPacked(Spare ?? Home);
        if (Index > 7) GetTree().ChangeSceneToPacked(Home);
        if (Index > 8) Queued = GD.Load<PackedScene>("res://queued.tscn");
        if (Queued != null) Leave(Queued);
        if (Index > 9)
        {
            AddChild(Both.Instantiate<Node3D>());
            Leave(Both);
        }
        if (Index > 10)
        {
            AddChild(Arena.Instantiate<Node3D>());
            GetTree().ChangeSceneToPacked(Arena);
        }
        foreach (var level in More)
            if (level != NextLevel) Leave(level);
    }

    [Simulate]
    void Follow()
    {
        if (Other != null && Index > 6) GetTree().ChangeSceneToPacked(Other.NextLevel);
    }

    void Leave(PackedScene level)
    {
        GetTree().ChangeSceneToPacked(level);
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e) => Spawn(new Portal());
}
