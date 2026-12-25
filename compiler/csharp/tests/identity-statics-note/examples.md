# Statics, registries and `Instance`

The comment above a method is the Purr it lowers to: its system's or handler's parameters, the name aside, and
after a colon what purrc says of its threads; a comment at a line's end is what that line becomes. Each class is
a file under `using PurrNet.Cheetah; using UnityEngine; using static PurrNet.Cheetah.Match;`; what they name
and don't show is the test's `Support.cs`.

```csharp
public class Coin : SimulatedIdentity
{
    public static int Collected;                  // one value for the match: a field of the singleton CoinStatics
    public int worth = 1;
    public int life = 3;

    // system (mut Coin coin, mut CoinStatics coinStatics): across threads, what the coins add being added after them
    [Simulate]
    void Tick()
    {
        life--;
        if (life > 0) return;
        Collected += worth;                       // coinStatics.Collected += coin.worth;
        Destroy(gameObject);
    }
}

public class Door : SimulatedIdentity
{
    public int needs = 3;
    public bool open;

    // system (mut Door door, CoinStatics coinStatics): across threads
    [Simulate]
    void Check() => open = Coin.Collected >= needs;
}
```

```csharp
using System.Collections.Generic;

public class Creep : SimulatedIdentity
{
    public static List<Creep> All = new List<Creep>();
    public int health = 10;
    public Vector3 at;

    void OnEnable() => All.Add(this);             // Unity's messages: each machine's own list, for plain C#
    void OnDisable() => All.Remove(this);
}

public class Tower : SimulatedIdentity
{
    public float range = 3;
    public int inRange;
    public int total;

    // system (Transform transform, mut Tower tower, query (Creep creep) everyCreep): across threads
    [Simulate]
    void Scan()
    {
        inRange = 0;
        foreach (Creep creep in Creep.All)        // foreach (var creep in everyCreep)
            if (Vector3.Distance(creep.at, transform.localPosition) < range) inRange++;
    }

    // system (mut Tower tower, query (with Creep) everyCreep): across threads
    [Simulate]
    void Tally() => total = Creep.All.Count;      // tower.total = CountOfCreep(everyCreep);
}
```

```csharp
public class GameManager : SimulatedIdentity
{
    public static GameManager Instance { get; private set; }   // GameManagerStatics.Instance, an Entity<GameManager>
    public int score;

    void Awake()                                  // Unity's message: plain C#, run by Unity on each machine, as written
    {
        if (Instance != null && Instance != this)
        {
            Destroy(gameObject);
            return;
        }
        Instance = this;
        DontDestroyOnLoad(gameObject);
    }

    public void AddScore(int amount) => score += amount;
}

public class Pickup : SimulatedIdentity
{
    public int worth = 5;
    public int seen;

    // system (mut Pickup pickup, World world, GameManagerStatics gameManagerStatics): across threads
    [Simulate]
    void Look()
    {
        if (GameManager.Instance == null) return; // if (!world.Has<GameManager>(gameManagerStatics.Instance)) return;
        seen = GameManager.Instance.score;        // world.Get<GameManager>(gameManagerStatics.Instance).score
    }

    // system (Pickup pickup, mut World world, GameManagerStatics gameManagerStatics): on one thread, an Edit of the one the static names
    [Simulate]
    void Give() => GameManager.Instance.AddScore(worth);   // world.Edit<GameManager>(gameManagerStatics.Instance, Instance) { GameManager_AddScore(Instance, pickup.worth); } // expect: PCS0938
}
```

```csharp
using System.Collections.Generic;

public class Ghost : SimulatedIdentity
{
    public static readonly List<Ghost> All = new List<Ghost>();
    public static int Alive => All.Count;         // read as its expression, where it is read
    public int seen;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned() => All.Add(this);   // the simulation's. Nothing is written for either
    [On<Events.Destroyed>]
    void OnDestroyed() => All.Remove(this);

    // system (mut Ghost ghost, query (with Ghost) everyGhost, mut World world, HauntStatics hauntStatics): on one thread, an Edit of the one the static names
    [Simulate]
    public void OnTick()
    {
        seen = Alive;                             // ghost.seen = CountOfGhost(everyGhost);
        Haunt.Instance?.Scare(seen);              // world.Edit<Haunt>(hauntStatics.Instance, Instance) { Haunt_Scare(Instance, ghost.seen); }
    }
}

public class Haunt : SimulatedIdentity
{
    public static Haunt Instance { get; private set; }   // HauntStatics.Instance, an Entity<Haunt>
    public int scares;

    // event(EarlySpawned) (World world, mut HauntStatics hauntStatics, with Haunt)
    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        if (Instance != null && Instance != this)
        {
            Destroy(gameObject);
            return;
        }
        Instance = this;
    }

    public void Scare(int by) => scares += by;
}
```
