using Godot;
using PurrNet.Cheetah;

// What its states have it do, and ask of it: a walk, a ray, a search, the clock
public partial class Wolf : SimulatedCharacterBody3D
{
    public WolfState state = new WanderState();
    public int seen;

    [Simulate]
    void Tick() => state.Tick(this);

    public void Go(WolfState next) => state = next;

    public void Walk(Vector3 speed)
    {
        Velocity = speed;
        MoveAndSlide();
    }

    public bool Grounded()
    {
        var hit = GetWorld3D().DirectSpaceState.IntersectRay(PhysicsRayQueryParameters3D.Create(GlobalPosition, GlobalPosition + Vector3.Down));
        return hit.Count > 0;
    }

    public int Pack()
    {
        int others = 0;
        foreach (var wolf in Match.FindAll<Wolf>())
            if (wolf != this)
                others++;
        return others;
    }

    public bool Late() => Match.Time > 1f;
}
