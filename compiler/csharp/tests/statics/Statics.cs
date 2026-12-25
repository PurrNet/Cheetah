// The game of ../identity-statics-note written by hand in static methods: its twin, whose schedule must be this
// one's. What a simulated class keeps in statics is a singleton here, as a person would write it: a counter is a
// field, a list every instance adds itself to is a query of the class, and `Instance` is an Entity field read
// through the World and changed in an Edit. Each system has the name the identity's method lowers to, so the two
// schedules are compared as they are.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Statics", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Coin : IComponent
{
    [Default(1)] public int worth;
    [Default(3)] public int life;
}

public struct CoinStatics : ISingleton { public int Collected; }

public struct Creep : IComponent
{
    [Default(10)] public int health;
    public float3 at;
}

public struct Door : IComponent
{
    [Default(3)] public int needs;
    public bool open;
}

public struct GameManager : IComponent { public int score; }

public struct GameManagerStatics : ISingleton { public Entity Instance; }

public struct Ghost : IComponent { public int seen; }

public struct Haunt : IComponent { public int scares; }

public struct HauntStatics : ISingleton { public Entity Instance; }

public struct Pickup : IComponent
{
    [Default(5)] public int worth;
    public int seen;
}

public struct Tower : IComponent
{
    [Default(3f)] public float range;
    public int inRange;
    public int total;
}

public struct CreepRow : IRow
{
    public Entity entity;
    public Creep creep;
}

public struct Any : IRow { public Entity entity; }

public static class Statics
{
    [Simulate]
    static void Coin_Tick(Entity entity, ref Coin coin, ref CoinStatics coinStatics)
    {
        coin.life--;
        if (coin.life > 0) return;
        coinStatics.Collected += coin.worth;
        entity.Destroy();
    }

    [Simulate]
    static void Door_Check(ref Door door, in CoinStatics coinStatics) => door.open = coinStatics.Collected >= door.needs;

    // `Alive` read as its expression (the count of the query), and the call through `Instance?.`: an Edit, no test
    [Simulate]
    static void Ghost_Update(ref Ghost ghost, [With<Ghost>] Query<Any> everyGhost, ref World world, in HauntStatics hauntStatics)
    {
        ghost.seen = CountOfGhost(everyGhost);
        int seen = ghost.seen;
        world.Edit(hauntStatics.Instance, (ref Haunt haunt) => { Scare(ref haunt, seen); }); // expect: PCS0938
    }

    // What a marked `Awake` with `Instance = this;` behind its guard lowers to, by hand
    [On<Events.EarlySpawned>, With<Haunt>]
    static void Haunt_Awake(Events.EarlySpawned spawned, Entity entity, World world, ref HauntStatics hauntStatics)
    {
        if (world.Has<Haunt>(hauntStatics.Instance) && hauntStatics.Instance != entity)
        {
            entity.Destroy();
            return;
        }
        hauntStatics.Instance = entity;
    }

    static void Scare(ref Haunt haunt, int by) => haunt.scares += by;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new GameManager());
        Spawn(new Coin { worth = 2 });
        Spawn(new Door());
        Spawn(new Creep { at = new float3(1, 0, 0) });
        Spawn(new Creep { at = new float3(9, 0, 0) });
        Spawn(new Tower(), new Transform());
        Spawn(new Pickup());
        Spawn(new Haunt());
        Spawn(new Ghost());
        Spawn(new Ghost());
    }

    [Simulate]
    static void Pickup_Look(ref Pickup pickup, World world, in GameManagerStatics gameManagerStatics)
    {
        if (!world.Has<GameManager>(gameManagerStatics.Instance)) return;
        pickup.seen = world.Get<GameManager>(gameManagerStatics.Instance).score;
    }

    [Simulate]
    static void Pickup_Give(in Pickup pickup, ref World world, in GameManagerStatics gameManagerStatics)
    {
        // C# keeps an `in` parameter out of a lambda: what the block takes is a local first
        int worth = pickup.worth;
        world.Edit(gameManagerStatics.Instance, (ref GameManager manager) => { AddScore(ref manager, worth); }); // expect: PCS0938
    }

    [Simulate]
    static void Tower_Scan(in Transform transform, ref Tower tower, Query<CreepRow> everyCreep)
    {
        tower.inRange = 0;
        foreach (var creep in everyCreep)
        {
            if (math.distance(creep.creep.at, transform.localPosition) < tower.range) tower.inRange++;
        }
    }

    [Simulate]
    static void Tower_Tally(ref Tower tower, [With<Creep>] Query<Any> everyCreep) => tower.total = CountOfCreep(everyCreep);

    static void AddScore(ref GameManager manager, int amount) => manager.score += amount;

    // What `Instance = this;` behind its guard means, by hand: the first manager made is the one
    [On<Events.EarlySpawned>, With<GameManager>]
    static void GameManager_KeepsInstance(Events.EarlySpawned spawned, Entity entity, World world, ref GameManagerStatics gameManagerStatics)
    {
        if (world.Has<GameManager>(gameManagerStatics.Instance) && gameManagerStatics.Instance != entity)
        {
            entity.Destroy();
            return;
        }
        gameManagerStatics.Instance = entity;
    }

    // How many entities a query has: what counting a list every one adds itself to gives. Each is a function of its
    // own, under the name the lowering gives its own, since the schedule now says of every loop in a function that
    // is handed its query how it runs, and the two schedules name the same functions
    static int CountOfCreep([With<Creep>] Query<Any> rows)
    {
        int count = 0;
        foreach (var row in rows) count += 1;
        return count;
    }

    static int CountOfGhost([With<Ghost>] Query<Any> rows)
    {
        int count = 0;
        foreach (var row in rows) count += 1;
        return count;
    }
}
