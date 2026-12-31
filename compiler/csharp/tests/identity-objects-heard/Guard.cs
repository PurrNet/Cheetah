using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Unshown", tickRate = 60, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Match.Spawn(new Guard());
}

public enum MoodKind { Calm, Angry }

public abstract class Mood { public float since; }
public class Calm : Mood { }
public class Angry : Mood { public int heat; }

public class Bag { public int gold; }

public struct Purse { public int count; public Bag bag; }

public struct Paid : IEvent { public int count; public Bag bag; }

// Plain C# is handed the match's objects of the game's own classes: by a handler of a change, alone and in a struct, and
// by one of an event. Nothing is said of any.
public class Guard : SimulatedIdentity
{
    public Mood mood;
    public MoodKind kind;
    public Bag bag = new Bag();
    public Purse purse;
    public Queue<int> orders = new Queue<int>();

    [Simulate]
    void Tick()
    {
        mood = new Angry { heat = 1 };
        kind = MoodKind.Angry;
        bag.gold += 1;
        purse.count += 1;
        purse.bag = new Bag { gold = 2 };
        orders.Enqueue(1);
        this.Send(new Paid { count = 1, bag = new Bag { gold = 1 } });
    }

    [OnChanged(nameof(mood)), Local]
    void Turned(Mood was, Mood now) => Debug.Log(now);

    [OnChanged(nameof(bag)), Local, Verified]
    void Counted(Bag now) => Debug.Log(now);

    // Told only that it changed, and told an enum
    [OnChanged(nameof(mood)), Local]
    void Felt() => Debug.Log(kind);

    [OnChanged(nameof(kind)), Local]
    void Kind(MoodKind was, MoodKind now) => Debug.Log(now);

    // In a struct
    [OnChanged(nameof(purse)), Local]
    void Filled(Purse was, Purse now)
    {
        Debug.Log(now.count - was.count);
        Debug.Log(now.bag);
    }

    [On<Paid>, Local]
    void Hear(Paid paid)
    {
        Debug.Log(paid.count);
        Debug.Log(paid.bag);
    }

    // The match's own handler is handed it
    [OnChanged(nameof(bag))]
    void Rose(Bag now) => kind = now.gold > 3 ? MoodKind.Calm : kind;

    void Start() => Debug.Log(orders.Count + bag.gold);
}
