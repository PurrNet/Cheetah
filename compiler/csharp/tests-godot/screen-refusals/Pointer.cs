using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "ScreenRefusals", tickRate = 60)]

public struct Main : IScene { }

public partial class Pointer : SimulatedIdentity
{
    public Vector2 Pixel;
    public Vector3 Spot;

    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined)
    {
        Spawn(new Pointer(), new Owner { player = joined.Player });
    }

    [Simulate, With<Owner>]
    void Track()
    {
        Pixel = GetViewport().GetMousePosition(); // expect: PCS0510
    }

    [Command, WithOwnership]
    public void Mark([Sender] PlayerID sender = default)
    {
        Spot = GetViewport().GetCamera3D().ProjectRayNormal(GetViewport().GetMousePosition()); // expect: PCS0510
    }
}
