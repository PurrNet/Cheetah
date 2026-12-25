// The game of identity-messages in static methods: what an identity's `Awake`, `OnEnable`, `Start`, `Update`,
// `FixedUpdate`, `OnDisable` and `OnDestroy` are, written out. `Start` is a handler of `Spawned`, which the engine sends
// each entity once every `EarlySpawned` of the entities made with it has run.

using PurrNet.Cheetah;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;
using Time = PurrNet.Cheetah.Builtins.Time;
using Transform = PurrNet.Cheetah.Builtins.Transform;

[assembly: Settings(title = "Messages", tickRate = 30, maxPlayers = 1)]

public struct Greeter : IComponent
{
    [Default(2f)] public float speed;
    public int awakeAt, enabledAt, startedAt, updates, steps;
    public int heard;
    public int sprouted;
}

public struct EveryListener : IRow { public Listener listener; }
public struct EverySprout : IRow { public Sprout sprout; }

public static class Greeters
{
    [On<Events.Spawned>]
    static void GreeterBegin(Events.Spawned spawned, ref Greeter greeter, ref Stamps stamps, Query<EveryListener> everyListener, Query<EverySprout> everySprout)
    {
        stamps.next += 1;
        greeter.startedAt = stamps.next;
        foreach (var listener in everyListener)
            greeter.heard += listener.listener.ready;
        foreach (var sprout in everySprout)
            greeter.sprouted += sprout.sprout.awakeAt;
    }

    [On<Events.EarlySpawned>, After(nameof(GreeterWake))]
    static void GreeterEnable(Events.EarlySpawned spawned, ref Greeter greeter, ref Stamps stamps)
    {
        stamps.next += 1;
        greeter.enabledAt = stamps.next;
    }

    [On<Events.EarlySpawned>]
    static void GreeterWake(Events.EarlySpawned spawned, ref Greeter greeter, ref Stamps stamps)
    {
        stamps.next += 1;
        greeter.awakeAt = stamps.next;
        Spawn(new Sprout());
    }

    [Simulate]
    static void Move(ref Transform transform, ref Greeter greeter, in Time time)
    {
        greeter.updates += 1;
        transform.localPosition += new float3(1, 0, 0) * greeter.speed * time.dt;
    }

    [Simulate]
    static void Step(ref Greeter greeter) => greeter.steps += 1;
}

public struct Listener : IComponent
{
    public Entity greeter;
    public int ready;
    public int awakeAt, startedAt, age;
    public int heard;
}

public static class Listeners
{
    [On<Events.EarlySpawned>]
    static void ListenerWake(Events.EarlySpawned spawned, ref Listener listener, ref Stamps stamps)
    {
        listener.ready = 1;
        stamps.next += 1;
        listener.awakeAt = stamps.next;
    }

    [On<Events.Spawned>]
    static void ListenerBegin(Events.Spawned spawned, ref Listener listener, ref Stamps stamps, in World world)
    {
        stamps.next += 1;
        listener.startedAt = stamps.next;
        if (world.Has<Greeter>(listener.greeter)) listener.heard = world.Get<Greeter>(listener.greeter).awakeAt;
    }

    [Simulate]
    static void Age(Entity entity, ref Listener listener)
    {
        listener.age += 1;
        if (listener.age == 3) entity.Destroy();
    }

    [On<Events.Destroyed>, After(nameof(ListenerDisable))]
    static void ListenerGone(Events.Destroyed destroyed, in Listener listener, ref Stamps stamps)
    {
        stamps.next += 1;
        stamps.destroyedAt = stamps.next;
        stamps.lastAge = listener.age;
    }

    [On<Events.Destroyed>, With<Listener>]
    static void ListenerDisable(Events.Destroyed destroyed, ref Stamps stamps)
    {
        stamps.next += 1;
        stamps.disabledAt = stamps.next;
    }
}

public struct Sprout : IComponent
{
    public int awakeAt, startedAt, grown;
}

public static class Sprouts
{
    [On<Events.EarlySpawned>]
    static void SproutWake(Events.EarlySpawned spawned, ref Sprout sprout, ref Stamps stamps)
    {
        stamps.next += 1;
        sprout.awakeAt = stamps.next;
    }

    [On<Events.Spawned>]
    static async PurrTask SproutBegin(Events.Spawned spawned, Sprout sprout, Stamps stamps)
    {
        sprout.startedAt = stamps.next + 1;
        await Wait.Ticks(2);
        sprout.grown = 1;
    }
}

public struct Stamps : ISingleton
{
    public int next, disabledAt, destroyedAt, lastAge;
}

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var greeter = Spawn(new Greeter(), new Transform());
        Spawn(new Listener { greeter = greeter });
    }
}
