using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// What the player looks at: their camera is the one thing of their machine's it can read
public class Gem : Pickup
{
    [ShouldPredict]
    protected override bool Wanted(PlayerID player)
    {
        var camera = PlayerCamera.Of(player);
        var to = transform.position - camera.position;
        return to.magnitude < 30 && Vector3.Dot(camera.rotation * Vector3.forward, to.normalized) > 0.5f;
    }
}
