using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Rigid bodies asked for", tickRate = 60)]

public struct Main : IScene { }

public static class Bodies
{
    public static RigidBody3D Loosened(this Node3D node) => node as RigidBody3D;
}

// `is RigidBody3D` is true of a crate and a car, and `as` gives them. A character and a platform have a body in the match
// too, and aren't one
public partial class Magnet : SimulatedArea3D
{
    [Export] public Node3D Thing;
    [Export] public Crate Held;
    public int Loose, Others;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Magnet());
        Spawn(new Crate());
        Spawn(new Car());
        Spawn(new Hero());
        Spawn(new Lift());
    }

    [On<Events.Touched>]
    void Pull(Events.Touched t)
    {
        if (t.Other is RigidBody3D rb) rb.ApplyCentralImpulse(Vector3.Up);
        if (t.Other is not RigidBody3D) Others += 1;
    }

    [Simulate]
    void Look()
    {
        Loose = 0;
        if (Thing is RigidBody3D) Loose += 1;
        if (Pushable(Thing)) Loose += 1;
        if (Held is RigidBody3D) Loose += 1;
        var body = Thing as RigidBody3D;
        if (body != null) Loose += 1;
        if (Found(Thing) != null && Loosest != null) Loose += 1;
        Thing.Loosened()?.ApplyCentralImpulse(Vector3.Up);
    }

    static bool Pushable(Node3D node) => node is RigidBody3D;

    // Code that does nothing but ask with `as`
    static RigidBody3D Found(Node3D node) => node as RigidBody3D;
    RigidBody3D Loosest => Thing as RigidBody3D;

    // This machine's own code asks Godot
    public override void _Process(double delta)
    {
        if (GetParent() is RigidBody2D) QueueRedraw();
    }

    void QueueRedraw() { }
}
