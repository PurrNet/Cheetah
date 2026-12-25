// The game of identity-clock in static methods: what a coroutine handler, `Invoke`, `InvokeRepeating` and a delayed
// `Destroy` are, written out. A handler that waits is `async`; a method called later is a handler of an event of its
// own, sent to the entity, that waits and calls it; and what is destroyed later is sent to the world, whose task
// waits and destroys it.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Clock", tickRate = 10, maxPlayers = 1)]

// The events, in the order the identities' are written: a schedule lists its handlers by their events

// What a Beeper's `Beep` tells the world
public struct Beeped : IEvent { }

public struct Lit : IEvent { }

// What `Invoke(nameof(Bang), delay)` sends the entity, which a handler waits in and then calls the method
public struct BangInvoked : IEvent
{
    public float seconds;
}

public struct SoonInvoked : IEvent
{
    public float seconds;
}

public struct BeepRepeated : IEvent
{
    public float seconds, every;
}

// Unity's Destroy(object, seconds), as the lowering writes it
public struct UnityDestroyAfter : IEvent
{
    public Entity entity;
    public float seconds;
}

public struct Beeper : IComponent
{
    [Default(0.3f)] public float delay;
    public int age, beeps, firstBeepAt, lastBeepAt, bangAt, soonAt;
}

public static class Beepers
{
    [Simulate]
    static void BeeperUpdate(Entity entity, ref Beeper beeper)
    {
        beeper.age += 1;
        if (beeper.age == 1)
        {
            entity.Send(new BangInvoked { seconds = beeper.delay });
            entity.Send(new SoonInvoked { seconds = 0 });
            entity.Send(new BeepRepeated { seconds = 0.2f, every = 0.5f });
        }
        if (beeper.age == 15) entity.Destroy();
    }

    public static void Bang(ref Beeper beeper) => beeper.bangAt = beeper.age;

    public static void Soon(ref Beeper beeper) => beeper.soonAt = beeper.age;

    public static void Beep(ref Beeper beeper)
    {
        beeper.beeps += 1;
        if (beeper.beeps == 1) beeper.firstBeepAt = beeper.age;
        beeper.lastBeepAt = beeper.age;
        Send(new Beeped());
    }
}

public struct Fuse : IComponent
{
    [Default(0.3f)] public float wait;
    public float none;
    public int age, worked;
    public bool ready;
    public int began, afterConstant, afterField, afterNone, afterWorked, afterNull, afterFixed, afterUntil, afterTrue, afterWhile, afterInner, ended;
    public int litAt, burntAt, coolAt;
}

public static class Fuses
{
    [Simulate]
    static void FuseUpdate(Entity entity, ref Fuse fuse)
    {
        fuse.age += 1;
        if (fuse.age == 2) entity.Send(new Lit());
        if (fuse.age == 20) fuse.ready = true;
    }

    [On<Events.Spawned>]
    static async PurrTask FuseStart(Events.Spawned spawned, Fuse fuse)
    {
        fuse.began = fuse.age + 1;
        await Wait.Seconds(0.5f);
        fuse.afterConstant = fuse.age;
        if (fuse.wait > 0) await Wait.Seconds(fuse.wait);
        else await Wait.Ticks(1);
        fuse.afterField = fuse.age;
        if (fuse.none > 0) await Wait.Seconds(fuse.none);
        else await Wait.Ticks(1);
        fuse.afterNone = fuse.age;
        {
            var seconds = Length(ref fuse);
            if (seconds > 0) await Wait.Seconds(seconds);
            else await Wait.Ticks(1);
        }
        fuse.afterWorked = fuse.age;
        await Wait.Ticks(1);
        fuse.afterNull = fuse.age;
        await Wait.Ticks(1);
        fuse.afterFixed = fuse.age;
        while (!fuse.ready) await Wait.Ticks(1);
        fuse.afterUntil = fuse.age;
        while (!(fuse.ready && fuse.age > 0)) await Wait.Ticks(1);
        fuse.afterTrue = fuse.age;
        while (fuse.age < 23) await Wait.Ticks(1);
        fuse.afterWhile = fuse.age;
        await Pause(2);
        fuse.afterInner = fuse.age;
        if (fuse.age > 0) return;
        fuse.ended = fuse.age;
    }

    static float Length(ref Fuse fuse)
    {
        fuse.worked += 1;
        return 0.2f;
    }

    static async PurrTask Pause(int ticks)
    {
        for (int i = 0; i < ticks; i++)
            await Wait.Ticks(1);
    }

    [On<Lit>]
    static async PurrTask FuseOnLit(Lit lit, Fuse fuse)
    {
        fuse.litAt = fuse.age;
        for (int i = 0; i < 3; i++)
        {
            if (i == 2) await Wait.Seconds(0.2f);
            else await Wait.Ticks(1);
        }
        fuse.burntAt = fuse.age;
        await Wait.Ticks(1);
        fuse.coolAt = fuse.age;
    }
}

public struct Shell : IComponent
{
    public Entity smoke;
    [Default(0.2f)] public float lifetime;
    public int age;
}

public static class Shells
{
    [Simulate]
    static void ShellUpdate(Entity entity, ref Shell shell, in World world)
    {
        shell.age += 1;
        if (shell.age != 2) return;
        if (world.Has<Smoke>(shell.smoke))
        {
            Send(new UnityDestroyAfter { entity = shell.smoke, seconds = 0.5f });
            Send(new UnityDestroyAfter { entity = shell.smoke, seconds = 0.9f });
        }
        Send(new UnityDestroyAfter { entity = entity, seconds = shell.lifetime });
    }
}

public struct Smoke : IComponent
{
    public int age;
}

public static class Smokes
{
    [Simulate]
    static void SmokeUpdate(ref Smoke smoke) => smoke.age += 1;

    [On<Events.Destroyed>]
    static void SmokeGone(Events.Destroyed destroyed, in Smoke smoke, ref Tally tally) => tally.smokeGoneAt = smoke.age;
}

public struct Spark : IComponent
{
    public int age;
}

public static class Sparks
{
    [Simulate]
    static void SparkUpdate(Entity entity, ref Spark spark)
    {
        spark.age += 1;
        if (spark.age == 3) Send(new UnityDestroyAfter { entity = entity, seconds = 0 });
    }
}

public struct Tally : ISingleton
{
    public int beeps, smokeGoneAt;
}

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var smoke = Spawn(new Smoke());
        Spawn(new Fuse());
        Spawn(new Beeper());
        Spawn(new Shell { smoke = smoke });
        Spawn(new Spark());
    }

    [On<Beeped>]
    static void Count(Beeped beeped, ref Tally tally) => tally.beeps += 1;
}

public static class Later
{
    [On<BangInvoked>]
    static async PurrTask BangInvoke(BangInvoked invoked, Beeper beeper)
    {
        if (invoked.seconds > 0) await Wait.Seconds(invoked.seconds);
        else await Wait.Ticks(1);
        Beepers.Bang(ref beeper);
    }

    [On<SoonInvoked>]
    static async PurrTask SoonInvoke(SoonInvoked invoked, Beeper beeper)
    {
        if (invoked.seconds > 0) await Wait.Seconds(invoked.seconds);
        else await Wait.Ticks(1);
        Beepers.Soon(ref beeper);
    }

    [On<BeepRepeated>]
    static async PurrTask BeepRepeat(BeepRepeated invoked, Beeper beeper)
    {
        if (invoked.seconds > 0) await Wait.Seconds(invoked.seconds);
        else await Wait.Ticks(1);
        while (true)
        {
            Beepers.Beep(ref beeper);
            if (invoked.every > 0) await Wait.Seconds(invoked.every);
            else await Wait.Ticks(1);
        }
    }
}

public static class Destroying
{
    [On<UnityDestroyAfter>]
    static async PurrTask UnityDestroyLater(UnityDestroyAfter after)
    {
        if (after.seconds > 0) await Wait.Seconds(after.seconds);
        after.entity.Destroy(); // expect: PCS0938
    }
}
