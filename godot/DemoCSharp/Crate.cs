using Godot;
using PurrNet.Cheetah;

// A simulated RigidBody3D that players and bullets can push. Restart puts it back.
public partial class Crate : SimulatedRigidBody3D
{
    public Vector3 Home;
    public Quaternion Facing = Quaternion.Identity;

    [On<Events.EarlySpawned>]
    void Setup()
    {
        Home = Position;
        Facing = Quaternion;
    }

    [On<Restarted>]
    void Reset()
    {
        Position = Home;
        Quaternion = Facing;
        LinearVelocity = Vector3.Zero;
        AngularVelocity = Vector3.Zero;
    }
}
