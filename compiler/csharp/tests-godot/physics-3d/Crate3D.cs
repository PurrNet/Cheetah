using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Physics3DTest", tickRate = 60)]

public struct Main : IScene { }

public partial class Crate3D : SimulatedRigidBody3D
{
    [Export] public AnimatableBody3D Deck;
    [Export] public AnimatableBody3D Ice;
    [Export] public Node3D Marker;
    public float DeckX;

    [Simulate]
    void Sail()
    {
        Deck.GlobalPosition += Vector3.Right; // expect: PCS0938
        Ice.GlobalPosition += Vector3.Right; // expect: PCS0938
    }

    [Simulate]
    void MoveDeck()
    {
        if (Deck == null || Marker == null) return;
        DeckX = Deck.Position.X;
        Marker.Position = Deck.Position;
        Deck.Position = Marker.Position + Vector3.Right;
    }

    public bool Grounded;
    public float YawRadians;
    public bool GateOpen;
    [Local] public float SeenSpeed;

    [OnChanged(nameof(Grounded)), Local, Verified]
    static void Confirmed(bool grounded, Crate3D body)
    {
        if (grounded) body.SeenSpeed = body.LinearVelocity.Y;
    }

    [OnChanged(nameof(Grounded))]
    static void Landed(bool grounded, Crate3D body)
    {
        if (grounded) body.LinearVelocity = Vector3.Zero;
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Crate3D());
    }

    [Simulate]
    void Step()
    {
        YawRadians = Rotation.Y;
        GateOpen = Rotation.Z < -1f;
        ApplyCentralImpulse(Vector3.Up * 0.5f);
        var space = GetWorld3D().DirectSpaceState;
        var query = PhysicsRayQueryParameters3D.Create(Position, Position + Vector3.Down * 2f, 6); // Not layer 1: the bake is told (// @layers ... masks)
        var hit = space.IntersectRay(query);
        Grounded = hit.Count > 0;
    }
}

public static class StaticBounce
{
    [View]
    static void Show(Crate3D body) { GD.Print(body.Grounded); }

    [On<Events.Spawned>, Local]
    static void Shown(Crate3D body) { body.SeenSpeed = body.LinearVelocity.Y; }

    [On<Events.Spawned>]
    static void SetupBody(Crate3D body) { body.LinearVelocity = Vector3.Up; }

    [On<Events.PlayerJoined>]
    static void Join(Crate3D body) { body.ApplyCentralImpulse(Vector3.Up); }

    [Simulate]
    static void BounceEq(Crate3D body)
    {
        body.ApplyCentralImpulse(Vector3.Up * 10);
        body.Grounded = true;
    }
}
