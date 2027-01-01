using Godot;
using PurrNet.Cheetah;

// What the player looks at: their camera is the one thing of their machine's it can read
public partial class Gem : SimulatedIdentity
{
    [ShouldPredict]
    bool IsInView(PlayerID player)
    {
        var camera = PlayerCamera.Of(player);
        var to = GlobalPosition - camera.Position;
        if (to.Length() > 90) GD.Print("far from ", camera.Position); // (A line in the log changes nothing)
        return to.Length() < 30 && (camera.Rotation * Vector3.Forward).Dot(to.Normalized()) > 0.5f;
    }
}
