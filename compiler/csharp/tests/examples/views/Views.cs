// Views and the coordinates they work in: local code that reads the match and writes local state. Written in C#.

using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Math = PurrNet.Cheetah.Math;

[assembly: Settings(title = "Views and coordinates", maxPlayers = 1)]

public struct Dot : IComponent
{
    public float2 position;
    public Color color;
    [Local] public bool selected;
    [Local] public Color outline; // The ring the engine draws around it
}

[Local]
public struct CameraSettings : ISingleton
{
    [Default(3f)] public float size; // The engine the game runs in sets it, from a slider of its own
}

// Where this machine looks, for the engine to point its own camera.
[Local]
public struct Camera : ISingleton
{
    public float2 center;
    public float size;                           // Half the height it shows, in the world's units
    [Default(1280f, 720f)] public float2 pixels; // Its picture's size, which the engine sets
    public float2 pointer;                       // The pointer, as a place in the world
}

public struct Main : IScene { }

public static class ViewsExample
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Dot { position = new float2(-1.5f, 0.6f), color = new Color(0.98f, 0.75f, 0.14f) });
        Spawn(new Dot { position = new float2(0, -0.6f), color = new Color(0.98f, 0.44f, 0.52f) });
        Spawn(new Dot { position = new float2(1.5f, 0.6f), color = new Color(0.18f, 0.83f, 0.75f) });
    }

    // A device's position, counted in pixels from the bottom left, as the place in the world the camera shows there.
    static float2 ToWorld(float2 position, in Camera camera)
    {
        var half = camera.pixels * 0.5f;
        return camera.center + (position - half) / half.y * camera.size;
    }

    // The camera applies to every view that runs after this one.
    [View, Native]
    static void Background(in CameraSettings settings, ref Camera camera)
    {
        camera.center = new float2(0);
        camera.size = settings.size;
    }

    // Run once for each Dot. Only its local fields can change here.
    [View, Native]
    static void Dots(ref Dot dot, in Devices devices, in Camera camera)
    {
        var pointer = devices.pointer;
        var world = ToWorld(pointer.position, camera);
        var hovered = Math.Length(world - dot.position) < 0.4f;
        if (hovered && pointer.press.down) dot.selected = !dot.selected;
        dot.outline = hovered || dot.selected ? Color.white : dot.color;
    }

    [View, Native]
    static void Pointer(in Devices devices, ref Camera camera)
    {
        camera.pointer = ToWorld(devices.pointer.position, camera);
    }

    // The slider's value, kept in its range.
    [View, Native]
    static void Controls(ref CameraSettings settings)
    {
        settings.size = Math.Clamp(settings.size, 2.5f, 4.5f);
    }
}
