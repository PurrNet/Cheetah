// Static classes of one namespace that name their members alike: each is its class's, as C# has it. Helpers, constants,
// overloads, generics, extensions, functions kept as values, the methods the simulation runs and what orders them, a
// class in a class and a struct's static methods.
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using PurrNet;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public struct Hit : IEvent { public int damage; }

public class Crate : SimulatedIdentity
{
    public const int Most = 3;
    public int x, z;

    [On<Events.EarlySpawned>, With<Main>] static void Setup() => Match.Spawn(new Crate(), new Gauge()).Send(new Hit { damage = 1 });

    static int Step(int x) => x + Most;

    [Simulate] void Tick() => x = Step(x);
}

public struct Gauge : IComponent
{
    public int value, most;

    public static int Step(int x) => x + 4;
    public int Twice() => value * 2;
}

public static class Left
{
    public const int Most = 1;
    public static readonly float3 Way = new float3(-1, 0, 0);
    public enum Side { Near, Far }

    public static int Step(int x) => x + Most;
    public static int Step(int x, int times) => Step(x) * times;
    public static T Pick<T>(T a, T b, bool first) => first ? a : b;
    public static int Doubled(this int x) => x * 2;
    static int Through(Func<int, int> of, int x) => of(x);

    // A name Purr keeps for itself, under a class's own
    public static int Spawn(int x) => x - 1;

    [DllImport("__Internal")] static extern float stb_perlin_noise3(float x, float y, float z, int xWrap, int yWrap, int zWrap);

    [Simulate] public static void Go(Crate crate) => crate.x = Step(crate.x) + Step(crate.x, 2) + Pick(1, 2, crate.x > 0) + crate.x.Doubled();

    [Simulate, After(nameof(Go))] static void Then(Crate crate) => crate.x = Through(Step, crate.x) + Spawn((int)Way.x) + (int)stb_perlin_noise3(0, 0, 0, 0, 0, 0);

    [On<Hit>] static void Heard(Hit hit, Crate crate) => crate.x -= hit.damage;

    [Command] static void Move(int by, Entity entity, ref Gauge gauge, [Sender] PlayerID sender) => gauge.value += by;
}

public static class Right
{
    public const int Most = 2;
    public static readonly float3 Way = new float3(1, 0, 0);

    public static int Step(int x) => x + Most;
    public static T Pick<T>(T a, T b, bool first) => first ? b : a;
    public static int Doubled(this int x, int more) => x * 2 + more;
    static int Through(Func<int, int> of, int x) => of(x);

    public static int Spawn(int x) => x - 2;

    [DllImport("__Internal", EntryPoint = "stb_perlin_noise3")] static extern float Noise(float x, float y, float z, int xWrap, int yWrap, int zWrap);

    // Another class's method of the same name, its own, and one by its text
    [Simulate, After(nameof(Left.Go)), Before(nameof(Last))] static void Go(Crate crate) => crate.z = Step(crate.z) + Left.Step(crate.z) + Pick(1, 2, crate.z > 0) + crate.z.Doubled(Crate.Most);

    [Simulate, After("Go")] static void Then(Crate crate) => crate.z = Through(Step, crate.z) + Through(Left.Step, crate.z) + Spawn((int)Way.x) + (int)Noise(0, 0, 0, 0, 0, 0);

    [Simulate] static void Last(Crate crate, ref Gauge gauge)
    {
        int Extra(int x) => x + Most;
        gauge.value = Gauge.Step(Extra(crate.z)) + gauge.Twice();
        gauge.most = Math.Far.Step(crate.x) + Near.Math.Step(crate.z);
    }

    [On<Hit>] static void Heard(Hit hit, Crate crate) => crate.z -= hit.damage;

    // Commands of one name that take other values: one name in C#, each its own in the simulation
    [Command] static void Move(float by, Entity entity, ref Gauge gauge, [Sender] PlayerID sender) => gauge.value += (int)by;

    [View, Native] static void Ask(Gauge gauge, Entity entity)
    {
        if (gauge.value == 1) PurrCommands.Move(2);
        if (gauge.value == 2) entity.Move(2.5f);
        if (gauge.value == 3) PurrCommands.Move(entity, 3);
    }

    // A class in a class, whose name another has in it too
    public static class Math
    {
        public static class Far { public const int Most = 5; public static int Step(int x) => x + Most; }
    }
}

public static class Near
{
    public static class Math { public const int Most = 6; public static int Step(int x) => x - Most; }
}

// A whole name with another class's in it
public static class Left_Step { public static int Go(int x) => Left.Spawn(x) + Right.Spawn(x); [Simulate] static void Run(Crate crate) => crate.x = Go(crate.x); }
