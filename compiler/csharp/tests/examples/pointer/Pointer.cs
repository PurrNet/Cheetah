// The pointer and the touchscreen, read from Devices into local state. Written in C#.

using System.Collections.Generic;
using PurrNet.Cheetah;
using Unity.Mathematics;
using Math = PurrNet.Cheetah.Math;

[assembly: Settings(title = "Pointer and touch")]

[Local]
public struct Main : IScene { } // Device inspection needs no match

// A finger on the touchscreen, in the play area.
public struct Finger
{
    public int slot; // 0 to 9
    public int id;
    public float2 start;
    public float2 at;
}

[Local]
public struct Trace : ISingleton
{
    // The play area's size, in the units devices report: the engine the game runs in sets it to its own picture's.
    [Default(1280f, 720f)] public float2 area;
    public int presses;
    public float flash;
    public float2 last;
    [Default("Move the pointer, then press.\nOn a touchscreen, try dragging several fingers.")] public string edge;

    // What the engine shows, each a place in the play area counted from its top left.
    public float2 at;
    public float ring; // Around the pointer, wider while it's held
    public float2 mouse;
    public List<Finger> fingers;
    public string status;
    public string summary;
}

public static class PointerExample
{
    // Devices count from the bottom left, the play area from its top left.
    static float2 InArea(float2 position, float2 area) => new float2(position.x, area.y - position.y);

    [View, Native]
    static void Inspect(in Devices devices, ref Trace trace)
    {
        var pointer = devices.pointer;
        var at = InArea(pointer.position, trace.area);

        trace.flash = Math.Max(0, trace.flash - Frame.dt);
        if (pointer.press.down)
        {
            trace.presses += 1;
            trace.last = at;
            trace.flash = 0.7f;
            trace.edge = "down: the press began";
        }
        if (pointer.press.up) trace.edge = "up: the press ended";

        trace.at = at;
        trace.ring = pointer.press.pressed ? 20 : 15;
        trace.status = $"held: {pointer.press.pressed}    presses: {trace.presses}";

        // A touch never moves the mouse: this stays at the mouse's position.
        trace.mouse = InArea(devices.mouse.position, trace.area);
        var held = 0;
        trace.fingers.Clear();
        for (var i = 0; i < devices.touchscreen.touches.Length; i++)
        {
            var touch = devices.touchscreen.touches[i];
            if (!touch.press.pressed) continue;

            held += 1;
            trace.fingers.Add(new Finger
            {
                slot = i,
                id = touch.id,
                start = InArea(touch.startPosition, trace.area),
                at = InArea(touch.position, trace.area),
            });
        }
        trace.summary = $"{held} fingers held; slots 0 to 9";
    }
}
