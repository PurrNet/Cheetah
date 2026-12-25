using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "ShapeCasts", tickRate = 60)]

public struct Main : IScene { }

// Casts a ball down from where it is, passing itself by, as GDScript's cast_motion does: how far it falls before it
// lands, 1 for all the way
public partial class Lander : SimulatedRigidBody3D
{
    public float Clear = 1f;
    public bool Near;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Lander());
    }

    [Simulate]
    void Probe()
    {
        var space = GetWorld3D().DirectSpaceState;
        var ball = new SphereShape3D { Radius = 0.5f };
        var query = new PhysicsShapeQueryParameters3D
        {
            Shape = ball,
            Transform = GlobalTransform,
            CollisionMask = 1,
            Exclude = new Godot.Collections.Array<Rid> { GetRid() },
        };
        query.Motion = Vector3.Down * 4f;
        var cast = space.CastMotion(query);
        Clear = cast[0];
        Near = cast[1] < 0.5f;
    }
}
