using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Shapes", tickRate = 60)]

public struct Main : IScene { }

// Another body's shape in a field, several, and some found by their paths
public partial class Vault : SimulatedStaticBody3D
{
    [Export] public CollisionShape3D Door;
    [Export] public CollisionShape3D[] Lasers;
    public bool Locked = true, Shut;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Spawn(new Vault());
        Spawn(new Hero());
        Spawn(new Witch());
    }

    [Simulate]
    void Watch()
    {
        Door.Disabled = !Locked;
        Shut = Door.Disabled = !Locked;
        foreach (var laser in Lasers) laser.Disabled = !Locked;
        if (Lasers.Length > 1) Lasers[1].SetDeferred("disabled", true);
        GetNode<CollisionShape3D>("Frame/Bolt").Disabled = !Locked;
        this.GetNode<CollisionShape3D>("%Hatch").SetDeferred(CollisionShape3D.PropertyName.Disabled, Locked);
        Shut = !Door.Disabled && !GetNode<CollisionShape3D>("Frame/Bolt").Disabled;
        CollisionLayer = Locked ? 1u : 4u;
    }

    [View]
    void Show() { if (Door.Disabled) GD.Print("open"); }
}
