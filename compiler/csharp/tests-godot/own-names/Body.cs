using Godot;
using PurrNet.Cheetah;

public partial class Body : SimulatedRigidBody3D
{
    public int Hits;
    public float Near;
    public Vector3 Turned;

    [Simulate]
    void Look()
    {
        var space = GetWorld3D().DirectSpaceState;
        var ray = PhysicsRayQueryParameters3D.Create(GlobalPosition, GlobalPosition + Vector3.Down * 4f);
        ray.Exclude = [GetRid()];
        var ownBody = space.IntersectRay(ray);
        if (ownBody.Count > 0) Hits++;
        ApplyImpulse(Vector3.Up, Vector3.Right);
        ApplyCentralForce(Vector3.Up * Near);
    }

    [OnChanged(nameof(Hits))]
    static void Struck(int hits, Body body) => body.LinearVelocity = Vector3.Up * hits;

    [On<Events.PlayerJoined>]
    static void Stop(Events.PlayerJoined e)
    {
        foreach (var body in FindAll<Body>()) body.Halt(0.5f);
    }

    void Halt(float keptAngles)
    {
        RotationDegrees += new Vector3(0, keptAngles, 0);
        LinearVelocity *= keptAngles;
        Turned = Rotation;
    }
}
