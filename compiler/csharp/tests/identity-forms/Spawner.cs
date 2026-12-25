using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.Serialization;

public class Spawner : SimulatedIdentity
{
    public int left = 3;

    // Mover's code reaches `transform`, so the entity is made with a Transform: Spawn(Mover { ... }, Transform)
    [Simulate]
    void Make()
    {
        if (left <= 0) return;
        left -= 1;
        Spawn(new Mover { velocity = Vector3.right });
        Spawn(new Health { hp = 10 }, new Burning());
    }

    // event(EarlySpawned) Spawner_Setup(with Spawner): AddComponent with values, and with none
    [On<Events.EarlySpawned>]
    void Setup(Events.EarlySpawned spawned)
    {
        AddComponent(new Health { hp = 50, regen = 2 });
        AddComponent<Medic>();
    }

    // A view makes this machine's own entities: Local.Spawn(Shielded), in the simulation's local code, a static view
    // (a class's own [View] is plain C#)
    [View, Native]
    static void Mark(Spawner spawner)
    {
        if (spawner.left == 1) Local.Spawn(new Shielded());
    }

    [Simulate]
    void Done()
    {
        if (left > 0) return;
        Match.Send(new Emptied());
        RemoveComponent<Medic>();
        Destroy(GetComponent<Health>());
        Destroy(this);
    }
}

public struct Emptied : IEvent { }

public struct Clock : ISingleton
{
    public float waited;
    public int flares;
}

public struct Main : IScene { }

// ---- Static methods take identities too, and read the tick's clock with no parameter ----

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Start(Events.EarlySpawned spawned)
    {
        Match.Spawn(new Spawner());
        Match.Spawn(new Health(), new Burning { heat = 2 }, new Shielded(), new Medic());
    }

    // system Wait(mut Clock clock, Time time)
    [Simulate]
    static void Wait(ref Clock clock) => clock.waited += Step(1);

    // float Step(Time time, float speed): a function that reads the clock is handed it by its callers
    static float Step(float speed) => speed * Match.deltaTime;

    // system Smolder(mut Health health, Burning burning, mut Clock clock): identities as a static method's parameters
    [Simulate]
    static void Smolder(Health health, Burning burning, ref Clock clock)
    {
        Singe(health, burning.heat);
        clock.flares += 1;
    }

    // void Singe(mut Health health, int heat): changed through a parameter, as a class is in C#
    static void Singe(Health health, int heat) => health.hp -= heat / 2;
}
