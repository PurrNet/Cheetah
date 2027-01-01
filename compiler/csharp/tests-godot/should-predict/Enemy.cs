using System.Collections.Generic;
using System.Linq;
using Godot;
using PurrNet.Cheetah;

public partial class Enemy : SimulatedCharacterBody3D
{
    public PlayerID Target;
    public Hero Prey;
    public List<Hero> Seen = new();
    [Export] public float Range = 5;

    public bool Hunting => Target != default;

    [ShouldPredict]
    protected virtual bool ChasesMe(PlayerID player) => Hunting && Target == player;

    [ShouldPredict] bool IsMine(PlayerID player) => OwnerId == player;

    [ShouldPredict] bool HuntsMine(PlayerID player) => Prey is Hero hero && hero.Who == player;

    [ShouldPredict]
    bool IsNear(PlayerID player)
    {
        foreach (var hero in Seen)
            if (hero.Who == player && hero.GlobalPosition.DistanceTo(GlobalPosition) < Range) return true; // expect: PCS0938
        return Seen.Any(h => h.Who == player && h.Team > 2); // expect: PCS0938
    }

    // What a ray meets
    [ShouldPredict]
    bool SeesMe(PlayerID player)
    {
        var space = GetWorld3D().DirectSpaceState;
        var ray = PhysicsRayQueryParameters3D.Create(Position, Position + Vector3.Forward * Range);
        ray.Exclude = new Godot.Collections.Array<Rid> { GetRid() };
        var hit = space.IntersectRay(ray);
        return hit.Count > 0 && hit["collider"].As<Node3D>() is Hero seen && seen.Who == player;
    }

    [Simulate]
    void Walk()
    {
        if (ChasesMe(OwnerId)) Velocity = Vector3.Forward;
        MoveAndSlide();
    }

    public override void _Process(double delta)
    {
        if (ChasesMe(default)) GD.Print("nobody is chased");
    }
}
