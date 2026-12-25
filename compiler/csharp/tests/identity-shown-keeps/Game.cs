// The game this folder's classes run in. A shown line never changes what the simulation computes, and it may make
// the simulation keep what the line is handed: a Marker's one use of its Transform is a line handed where it stands,
// which gives its entities a Transform to keep, a Fuse's task keeps a count for each run of lines it sends, and a
// Flare's coroutine keeps its entity and its counts while it waits (Unity's own ways to wait: Flare.cs). The
// suites build the game twice, as it lowers and with every shown line deleted, and run the two tick for tick
// (compiler/tests: purrc_shown_keeps_same): the same entities and the same values of every field code reads, where
// the two worlds' hashes are not the same.
using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public struct Struck : IEvent
{
    public int damage;
}

public struct Lit : IEvent { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Marker());
        Spawn(new Marker { hits = 3 });
        Spawn(new Marker { hits = 40 });
        Spawn(new Fuse());
        Spawn(new Fuse { length = 2 });
        Spawn(new Flare());
        Spawn(new Flare { heat = 2 });
    }

    [Simulate]
    static void Strike(in Marker marker, Entity entity, in Time time)
    {
        if (time.tick % 4 == 1)
            entity.Send(new Struck { damage = marker.hits % 3 + 1 });
    }

    // A fuse is lit again while the task of the time before still waits: each task has its own count
    [Simulate]
    static void Light(in Fuse fuse, Entity entity, in Time time)
    {
        if (time.tick % 9 == 2)
            entity.Send(new Lit());
    }

    // ...and a flare while its coroutine of the time before still waits (two waits of six ticks each, lit every eleven)
    [Simulate]
    static void Flash(in Flare flare, Entity entity, in Time time)
    {
        if (time.tick % 11 == 3)
            entity.Send(new Lit());
    }
}
