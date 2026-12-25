using Godot;
using PurrNet.Cheetah;

// Casts a rectangle along x from where it is, passing itself by: how far it moves before it meets a body
public partial class Prober2D : SimulatedRigidBody2D
{
    public float Clear = 1f;

    [On<Events.PlayerJoined>]
    static void Join(Events.PlayerJoined e) => Match.Spawn(new Prober2D());

    [Simulate]
    void Probe()
    {
        var space = GetWorld2D().DirectSpaceState;
        var query = new PhysicsShapeQueryParameters2D
        {
            Shape = new RectangleShape2D { Size = new Vector2(8f, 8f) },
            Transform = GlobalTransform,
            Motion = Vector2.Right * 40f,
            Exclude = new Godot.Collections.Array<Rid> { GetRid() },
        };
        var cast = space.CastMotion(query);
        Clear = cast[0];
    }
}
