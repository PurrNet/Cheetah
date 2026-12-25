using Godot;
using PurrNet.Cheetah;

public partial class BadBody : SimulatedRigidBody3D
{
    [View] void ShowSpeed() => GD.Print(LinearVelocity); // expect: PGC0010

    // Plain code: the match shows its own place and speed on the next frame
    public override void _Process(double delta)
    {
        Position = Vector3.Up; // expect: PCS0506
        LinearVelocity = Vector3.Up; // expect: PCS0506
        this.CollisionLayer = 2; // expect: PCS0506
        Visible = false;
        var preview = new BadBody();
        preview.Position = Vector3.Up;
    }

    [View] static void Invalid(SimulatedRigidBody3D body) { } // expect: PCS0553
    [View] static void Push(BadBody body) { body.ApplyCentralImpulse(Vector3.Up); } // expect: PCS0553
}

public static class PhysicsHud
{
    public static void Show(BadBody ball, RigidBody3D native)
    {
        GD.Print(ball.AngularVelocity); // expect: PGC0010
        GD.Print(native.LinearVelocity);
    }
}
