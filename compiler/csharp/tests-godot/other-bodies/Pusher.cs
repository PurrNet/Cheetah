using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// Changes other nodes' bodies by Godot's own names, before the step that moves them
public partial class Pusher : SimulatedIdentity
{
    [Export] public Ball Other;
    [Export] public StaticBody3D Wall;
    [Export] public CharacterBody3D Someone;
    [Export] public Kicker Mate;
    [Export] public Node3D[] Marks;
    public float Height;

    [Simulate] void Push() => Other.ApplyCentralImpulse(Vector3.Up); // expect: PCS0938
    [Simulate] void Speed() => Other.LinearVelocity = Vector3.Up; // expect: PCS0938
    [Simulate] void Layers() => Other.SetCollisionLayerValue(3, true); // expect: PCS0938

    [Simulate]
    void Masks()
    {
        Other.CollisionMask |= 4; // expect: PCS0938
        Other.CollisionLayer &= ~2u;
        Other.CollisionLayer = 5;
    }

    // Godot's own body types name a body too
    [Simulate]
    void Move()
    {
        Wall.Position += Vector3.Up; // expect: PCS0938
        Height = Wall.Position.Y + Someone.GlobalPosition.Y; // expect: PCS0938
    }

    // A node reached through another's field, or in a list: only that node is changed
    [Simulate]
    void Through()
    {
        if (!Mate.Alive) return;
        Mate.Other.LinearVelocity = Vector3.Zero; // expect: PCS0938
        Marks[0].Position = Vector3.Up; // expect: PCS0938
        foreach (var mark in Marks) mark.Position += Vector3.Right; // expect: PCS0938
    }
}
