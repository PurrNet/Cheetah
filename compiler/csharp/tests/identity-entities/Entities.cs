// The entities example again, as simulated identities: classes that are components, with the code of the entities
// that have them. Its twin, in static methods, is ../examples/entities, and twin.txt has the test compare their
// schedules. What the twin says with [With] and [Without] is a test at a method's top here; its `Entity entity`
// parameter is the identity's own entity; its commands are methods, called as methods.

using PurrNet;
using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Math = PurrNet.Cheetah.Math;

[assembly: Settings(title = "Entities", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

// This machine's side: what the pointer is on, and the counts to show with the line that says them.
[Local]
public struct Pointing : ISingleton
{
    public float2 world;
    public bool down;
    public bool onBall;
    public int balls;
    public int poisoned;
    public string status;
}

[Local]
public struct Camera : ISingleton
{
    public float2 center;
    public float size; // Half the height of the world it shows
    [Default(640f, 480f)] public float2 screen;
}

// What belongs to no entity stays in static methods. Views run in the order they're written, so this class is in
// two parts, around the balls' own.
public static partial class Entities
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Ball { position = new float2(-1.2f, 0.4f) }, new Health());
        Spawn(new Ball { position = new float2(0, -0.3f) }, new Health(), new Poisoned());
        Spawn(new Ball { position = new float2(1.2f, 0.5f) }, new Health());
    }

    [Command]
    static void Drop(float2 at, [Sender] PlayerID sender)
    {
        Spawn(new Ball { position = at }, new Health { value = 40 });
    }

    static float2 ToWorld(in Camera camera, float2 place)
    {
        return camera.center + (place - camera.screen * 0.5f) * (camera.size * 2 / camera.screen.y);
    }

    [View, Native]
    static void Begin(in Devices devices, ref Pointing pointing, ref Camera camera)
    {
        camera.center = new float2(0);
        camera.size = 2.2f;
        pointing.world = ToWorld(camera, devices.pointer.position);
        pointing.down = devices.pointer.press.down;
        pointing.onBall = false;
        pointing.balls = 0;
        pointing.poisoned = 0;
    }
}
