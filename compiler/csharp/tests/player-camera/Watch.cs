// Each player's camera, which every input of a game in Unity carries: read in simulated code
// and in a native view, by its Unity names, as the simulation's PurrPlayerCamera.

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Watch", maxPlayers = 4)]

public struct Watched : ISingleton
{
    public PlayerID watching;
    public Vector3 eye;
    public Vector3 forward;
    public float fov;
    public bool flat;
}

[Local]
public struct Lens : ISingleton
{
    public float halfHeight;
}

public struct Main : IScene { }

public static class Watch
{
    [Simulate]
    static void Look(ref Watched watched)
    {
        PlayerCamera cam = PlayerCamera.Of(watched.watching);
        watched.eye = cam.position;
        watched.forward = cam.rotation * Vector3.forward;
        watched.fov = cam.fieldOfView;
        watched.flat = cam.orthographic;
    }

    [View, Native]
    static void Frame(in Watched watched, ref Lens lens)
    {
        var cam = PlayerCamera.Of(watched.watching);
        lens.halfHeight = cam.orthographic ? cam.orthographicSize : cam.farClipPlane * Mathf.Tan(cam.fieldOfView * 0.5f * Mathf.Deg2Rad);
    }
}
