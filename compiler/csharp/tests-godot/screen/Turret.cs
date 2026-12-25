using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// The camera and the pointer in simulated code: the owner's, worked out on the owner's machine each frame and sent as
// their input. Each value the code reads is one field; the same question asked twice is one
[assembly: Settings(title = "Screen", tickRate = 60)]

public struct Main : IScene { }

public partial class Turret : SimulatedIdentity
{
    public Vector3 AimFrom, AimDir, Ground;
    public Vector2 Corner, Fraction;
    public float Fov;
    public bool Behind;

    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined)
    {
        Spawn(new Turret(), new Owner { player = joined.Player });
    }

    [Simulate, With<Owner>]
    void Aim()
    {
        var camera = GetViewport().GetCamera3D();
        Vector2 mouse = GetViewport().GetMousePosition();
        AimFrom = camera.ProjectRayOrigin(mouse);
        AimDir = camera.ProjectRayNormal(GetViewport().GetMousePosition());
        Ground = Lift(camera.ProjectPosition(mouse, 10f));
        Corner = camera.UnprojectPosition(Vector3.Zero);
        Fraction = mouse / GetViewport().GetVisibleRect().Size;
        Fov = camera.Fov * 0.5f;
        Behind = camera.IsPositionBehind(new Vector3(0f, 0f, 5f));
    }

    static Vector3 Lift(Vector3 at) => at + Vector3.Up;
}
