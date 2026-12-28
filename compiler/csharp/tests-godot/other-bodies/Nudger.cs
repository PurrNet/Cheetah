using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// Sets another's body from what that body is now: the value is read from the Edit that changes it
public partial class Nudger : SimulatedIdentity
{
    [Export] public Ball Other;
    [Export] public Ball Second;
    [Export] public Nudger Twin;

    [Simulate]
    void Place()
    {
        if (!Other.Alive) return;
        Other.Position = Other.Position + Vector3.Up;
        Other.GlobalPosition = Other.GlobalPosition.Lerp(Vector3.Zero, 0.5f);
    }

    [Simulate]
    void Turn()
    {
        if (!Other.Alive) return;
        Other.Rotation = Other.Rotation * 0.5f;
        Other.Quaternion = Other.Quaternion.Slerp(Quaternion.Identity, 0.5f);
    }

    [Simulate]
    void Slow()
    {
        if (!Other.Alive) return;
        Other.LinearVelocity = Other.LinearVelocity * 0.5f;
        Other.AngularVelocity = Other.LinearVelocity + Other.AngularVelocity;
        Other.Rewind = !Other.Rewind;
    }

    // Its angles in the world: a body's are its own, and another node's are worked out under what it is under
    [Simulate]
    void Aim()
    {
        if (!Other.Alive || !Twin.Alive) return;
        Other.GlobalRotation = Other.GlobalRotation * 0.5f;
        Other.GlobalRotation += Vector3.Up;
        Twin.GlobalRotation = Twin.GlobalRotation * 0.5f;
    }

    // Another ball's body is still read from the World
    [Simulate]
    void Follow()
    {
        if (!Other.Alive || !Second.Alive) return;
        Other.LinearVelocity = Other.LinearVelocity + Second.LinearVelocity;
        Other.Position = Second.Position;
    }
}
