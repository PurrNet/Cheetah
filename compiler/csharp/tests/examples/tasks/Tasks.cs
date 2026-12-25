// Tasks: handlers that wait, and go on where they stopped. Written in C#.

using PurrNet;
using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Math = PurrNet.Cheetah.Math;
using Time = PurrNet.Cheetah.Builtins.Time;

[assembly: Settings(title = "Tasks", tickRate = 30, maxPlayers = 1)]

public struct Runner : IComponent
{
    public float angle;
    [Default(1f)] public float speed;
    [Local] public float2 shown; // Where on the track and in which color this machine shows it: its host engine reads them
    [Local] public Color shade;
}

public struct Round : ISingleton
{
    public int count;     // 3, 2, 1 while it counts down
    public bool running;
    public bool busy;
}

public struct RoundStarted : IEvent { }
public struct Boost : IEvent { }

public struct Main : IScene { }

// What this machine shows of the round, which its host engine reads, and its "Start the round" button: the host
// enables it while `canStart` and sets `start` when it's pressed.
[Local]
public struct Hud : ISingleton
{
    public string word; // 3, 2, 1, then GO
    public string hint;
    public bool canStart;
    public bool start;
}

// How this machine looks at the track. Its views say where from, and its host engine shows that on a screen whose
// size it sets here: the pointer's position is a place on that screen.
[Local]
public struct Camera : ISingleton
{
    public float2 center;
    public float size; // Half the height of the world it shows
    [Default(640f, 480f)] public float2 screen;
}

public static class TasksExample
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        for (var i = 0; i < 3; i++) Spawn(new Runner { angle = i * 2.1f });
    }

    [Command]
    static void StartRound(ref Round round, [Sender] PlayerID sender)
    {
        if (round.busy) return;
        round.busy = true;
        Send(new RoundStarted { });
    }

    // One task for the whole round: it waits, and goes on where it stopped.
    [On<RoundStarted>]
    static async PurrTask Countdown(RoundStarted started, Round round)
    {
        for (var i = 3; i > 0; i--)
        {
            round.count = i;
            await Wait.Seconds(1);
        }
        round.count = 0;
        round.running = true;
        await Wait.Seconds(5);
        round.running = false;
        round.busy = false;
    }

    [Command, With<Runner>]
    static void Dash([Sender] PlayerID sender, Entity entity)
    {
        entity.Send(new Boost { });
    }

    // A task for each runner that dashes. It gets the runner again after the
    // wait, as it is then, and ends by itself if the runner is gone.
    [On<Boost>]
    static async PurrTask Sprint(Boost boost, Runner runner)
    {
        runner.speed = 4;
        await Wait.Seconds(0.6f);
        runner.speed = 1;
    }

    [Simulate]
    static void Run(ref Runner runner, in Round round, in Time time)
    {
        if (round.running) runner.angle += runner.speed * time.dt;
    }

    // A place on the screen, as the devices give it (y up), in the world.
    static float2 ToWorld(in Camera camera, float2 place)
    {
        return camera.center + (place - camera.screen * 0.5f) * (camera.size * 2 / camera.screen.y);
    }

    [View, Native]
    static void Track(in Round round, ref Camera camera, ref Hud hud)
    {
        camera.center = new float2(0, -0.2f);
        camera.size = 2.3f;
        var word = round.count > 0 ? $"{round.count}" : round.running ? "GO" : "";
        hud.word = word;
    }

    [View, Native]
    static void Runners(ref Runner runner, in Round round, in Devices devices, in Camera camera)
    {
        var at = new float2(Math.Cos(runner.angle), Math.Sin(runner.angle)) * 1.5f;
        runner.shown = at;
        runner.shade = runner.speed > 1 ? Color.white : new Color(0.98f, 0.75f, 0.14f);
        var pointer = ToWorld(camera, devices.pointer.position);
        if (round.running && devices.pointer.press.down && Math.Distance(pointer, at) < 0.4f) PurrCommands.Dash();
    }

    [View, Native]
    static void Controls(in Round round, ref Hud hud)
    {
        hud.hint = round.running ? "Tap a runner to make it dash" : "A round is a task that waits";
        hud.canStart = !round.busy;
        if (hud.start && hud.canStart) PurrCommands.StartRound();
        hud.start = false;
    }
}
