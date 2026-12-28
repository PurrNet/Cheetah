using Godot;
using PurrNet.Cheetah;

// Pushes beside a body's middle: one line each, so that the `else` holds the whole of one.
public partial class Kicker2D : SimulatedRigidBody2D
{
    [Export] public Crate2D Crate;
    public int Contacts;

    [On<Events.PlayerJoined>]
    static void Join(Events.PlayerJoined e) => Match.Spawn(new Kicker2D());

    [On<Events.Touched2D>]
    void Enter(Events.Touched2D touch)
    {
        if (touch.Other is not Crate2D) return;
        Contacts++;
    }

    [On<Events.Hit2D>]
    void Struck(Events.Hit2D hit)
    {
        if (hit.Other is Crate2D && hit.Speed > 200f) ApplyCentralImpulse(hit.Normal * hit.Point.X);
    }

    [Simulate]
    void Kick()
    {
        if (Crate == null)
            ApplyForce(Vector2.Up * 10f, Vector2.Right);
        else
            ApplyImpulse(position: Vector2.Right, impulse: Vector2.Up);
        if (Crate == null) return;
        Crate.ApplyImpulse(Crate.LinearVelocity, Vector2.Right);
        Crate.ApplyCentralForce(Vector2.Up);
        Crate.ApplyTorque(3f);
        if (Contacts > 0) Crate.Deliver();
        else Crate.Cast();
    }

    // Another's body set from what it is now
    [Simulate]
    void Nudge()
    {
        if (Crate == null) return;
        Crate.LinearVelocity = Crate.LinearVelocity * 0.5f;
        Crate.AngularVelocity = Crate.AngularVelocity * 0.5f;
        Crate.Position = Crate.Position + Vector2.Up;
        Crate.Rotation = Crate.Rotation * 0.5f;
    }
}
