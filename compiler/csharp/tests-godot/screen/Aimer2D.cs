using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// The 2D camera: where the pointer is in the canvas's world, and what the camera looks at
public partial class Aimer2D : SimulatedIdentity2D
{
    public Vector2 Target, Center;

    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined)
    {
        Spawn(new Aimer2D(), new Owner { player = joined.Player });
    }

    [Simulate, With<Owner>]
    void Follow()
    {
        Target = GetGlobalMousePosition();
        Center = GetViewport().GetCamera2D().GetScreenCenterPosition() + GetViewportRect().Size * 0.5f;
    }
}
