// The system queries example again, as simulated identities. Its twin, in static methods, is ../examples/systems,
// and twin.txt has the test compare their schedules. A filter is said three ways here, all the same in Purr: a test
// at a method's top that returns, the class the method is in, and [With]/[Without] as the twin writes them.

using PurrNet;
using PurrNet.Cheetah;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "System queries", tickRate = 30, maxPlayers = 1)]

// Which view's filters a body matches: the engine the game runs in colors it by this.
public enum Lane : byte { Excluded, Active, Blocked }

public struct Demo : ISingleton
{
    [Default(true)] public bool running;
}

// What this machine shows around the bodies.
[Local]
public struct Panel : ISingleton
{
    public float2 center; // Where its camera looks, and half the height it shows
    public float size;
    public string button; // What the engine's button says: the engine sets `pressed` when it's pressed
    public bool pressed;
}

public struct Main : IScene { }

public static partial class Systems
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        for (var i = 0; i < 3; i++)
        {
            Spawn(new Body { position = new float2(i * 1.2f - 1.2f, 1) }, new Moving());
            Spawn(new Body { position = new float2(i * 1.2f - 1.2f, 0) }, new Moving(), new Frozen());
            Spawn(new Body { position = new float2(i * 1.2f - 1.2f, -1) });
        }
    }

    // The button calls a command instead of changing match state in a view.
    [Command]
    static void SetRunning(bool value, ref Demo demo, [Sender] PlayerID sender)
    {
        demo.running = value;
    }

    [View, Native]
    static void Background(ref Panel panel)
    {
        panel.center = new float2(0);
        panel.size = 3;
    }
}
