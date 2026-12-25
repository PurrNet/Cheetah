using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// Each player's camera as their input says, read with Godot's meanings (a camera looking along
// its -z, Size the whole height), and the viewport camera's clip planes, field of view and size read of the camera
// every input carries, not sent again
[assembly: Settings(title = "PlayerCamera", tickRate = 60)]

public struct Main : IScene { }

public partial class Watcher : SimulatedIdentity
{
    public PlayerID Watching;
    public Vector3 Eye, Forward;
    public float HalfHeight, Reach, Start, Lens, Tall;

    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined)
    {
        Spawn(new Watcher { Watching = joined.Player }, new Owner { player = joined.Player });
    }

    [Simulate, With<Owner>]
    void Look()
    {
        PlayerCamera cam = PlayerCamera.Of(Watching);
        Eye = cam.Position;
        Forward = cam.Rotation * Vector3.Forward;
        HalfHeight = cam.Orthographic ? cam.Size * 0.5f : cam.Far * Mathf.Tan(Mathf.DegToRad(cam.Fov) * 0.5f);
        var view = GetViewport().GetCamera3D();
        Reach = view.Far;
        Start = view.Near;
        Lens = view.Fov;
        Tall = view.Size;
    }
}
