// The game this folder's classes run in: its scene, what it starts with, and systems that send their events on a
// schedule. The suites build it twice, as it lowers and with every View and raise deleted, and run the two tick for
// tick (compiler/tests: purrc_shown_lines_same): what only shows never changes the simulation.
using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

// Sent to the entity a Hit was for, by a handler of this file: an event only local code hears, as a made event is,
// but sent to the entity. One for an entity gone by its turn is dropped, where a made event is sent to the world
// with the entity among its values and is heard.
public struct Echoed : IEvent { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Health());
        Spawn(new Health { health = 30, maxHealth = 30 });
        Spawn(new Health { health = 12, maxHealth = 12 });
        Spawn(new Arena.Player(), new Transform { localPosition = new float3(1, 2, 3) });
        Spawn(new Arena.Player { lives = 2 }, new Transform());
        Spawn(new Turret());
        Spawn(new Turret { shots = 2 });
        Spawn(new Painter());
    }

    // The weakest takes two hits in one tick: the second is handled after the first has had the entity destroyed
    [Simulate]
    static void Hurt(in Health health, Entity entity, in Time time)
    {
        if (time.tick % 5 != 0)
            return;
        entity.Send(new Hit { damage = 4 });
        if (health.maxHealth == 12)
            entity.Send(new Hit { damage = 5 });
    }

    [On<Hit>]
    static void Echo(Hit hit, in Health health, Entity entity) => entity.Send(new Echoed());

    [Simulate]
    static void Play(in Arena.Player player, Entity entity, in Time time)
    {
        if (time.tick % 7 == 1)
            entity.Send(new Arena.Jumped { height = time.tick * 0.5f });
        if (time.tick % 7 == 4)
            entity.Send(new Arena.Landed());
        if (time.tick % 6 == 2)
            entity.Send(new Arena.Scored { points = time.tick % 9, by = entity });
        if (time.tick % 11 == 3)
            entity.Send(new Arena.Steps { count = 2 });
    }
}
