// A first ball: a component, a scene, two systems and a view. Written in C#.

using PurrNet.Cheetah;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;
using Math = PurrNet.Cheetah.Math;
using Time = PurrNet.Cheetah.Builtins.Time;

public struct Body : IComponent
{
    public float2 position;
    public float2 velocity;
    [Default(20f)] public float radius;
    [Local] public float2 shown; // Where this machine shows it: the host engine reads it
}

public struct Ball : IComponent { }

public struct Main : IScene { }

public static class FirstBall
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { velocity = new float2(160, 120) }, new Ball());
    }

    [Simulate]
    static void Move(ref Body body, in Time time)
    {
        body.position += body.velocity * time.dt;
    }

    [Simulate, With<Ball>]
    static void Bounce(ref Body body)
    {
        if (Math.Abs(body.position.x) > 160) body.velocity.x = -body.velocity.x;
        if (Math.Abs(body.position.y) > 160) body.velocity.y = -body.velocity.y;
    }

    [View, Native, With<Ball>]
    static void ShowBalls(ref Body body)
    {
        body.shown = body.position;
    }
}
