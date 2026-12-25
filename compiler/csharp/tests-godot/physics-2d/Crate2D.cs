using Godot;
using PurrNet.Cheetah;

public partial class Crate2D : SimulatedRigidBody2D
{
    [Export] public AnimatableBody2D Deck;
    [Export] public AnimatableBody2D Ice;
    [Export] public Node2D Marker;
    public float DeckX;

    [Simulate]
    void Sail()
    {
        Deck.GlobalPosition += Vector2.Right; // expect: PCS0938
        Ice.GlobalPosition += Vector2.Right; // expect: PCS0938
    }

    [Simulate]
    void MoveDeck()
    {
        if (Deck == null || Marker == null) return;
        DeckX = Deck.Position.X;
        Marker.Position = Deck.Position;
        Deck.Position = Marker.Position + Vector2.Right;
    }

    public float Spin;

    public void Cast()
    {
        Spin = 0;
        CollisionLayer = 4;
        CollisionMask = 7;
    }

    public void Deliver()
    {
        Cast();
        LinearVelocity = Vector2.Zero;
    }

    [Simulate]
    static void SpinCrate(Crate2D mine)
    {
        mine.ApplyTorqueImpulse(mine.Spin);
        mine.LinearVelocity = Vector2.Up;
    }
}
