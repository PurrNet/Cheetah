using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

// Test-only: a thousand of these hear each broadcast (listeners.gd).
public struct Rung : IEvent
{
    public int Count;
    public float Loudness;
    public Vector3 From;
}

public struct Listed : IEvent
{
    public List<int> Numbers;
}

public struct Called : IEvent
{
    public int Count;
}

public partial class Listener : SimulatedIdentity
{
    [Local] public int Heard;
    [Local] public int HeardVerified;
    [Local] public int Bare;
    [Local] public float Loudest;
    [Local] public int Length;
    [Local] public int Went;

    // ...and what code subscribes, each handler in its turn
    static int told, toldLists;
    public void Tell(int handlers)
    {
        for (int i = 0; i < handlers; i++) PurrEvents.Subscribe<Rung>(OnTold);
        PurrEvents.Subscribe<Listed>(OnList);
        PurrEvents.Subscribe<Listed>(OnList);
    }
    // ...or subscribes of one node: each hears its own events alone
    [Local] int own, ownVerified, order;
    public void TellOwn()
    {
        Subscribe<Rung>(OnOwn);
        Subscribe<Rung>(OnOwnVerified, verified: true);
        Subscribe<Rung>(Stop);
    }
    void OnOwn(Rung e) => own += e.Count;
    void OnOwnVerified(Rung e)
    {
        ownVerified += e.Count;
        order = order * 10 + 2;
    }
    void Stop()
    {
        order = order * 10 + 1;
        Unsubscribe<Rung>(Stop); // As it's heard: the others still are
    }
    public int GetOwn() => own * 1000 + ownVerified;
    public int GetOrder() => order;
    static void OnTold(Rung e) => told += e.Count;
    static void OnList(Listed e)
    {
        e.Numbers.Add(1);
        toldLists = toldLists * 10 + e.Numbers.Count;
    }
    public int GetTold() => told;
    public int GetToldLists() => toldLists;

    public int GetHeard() => Heard;
    public int GetHeardVerified() => HeardVerified;
    public int GetBare() => Bare;
    public float GetLoudest() => Loudest;
    public int GetLength() => Length;
    public int GetWent() => Went;

    [On<Rung>, Local]
    void Hear(Rung e)
    {
        Heard += e.Count;
        Loudest = Mathf.Max(Loudest, e.Loudness + e.From.X);
        e.Count = 100; // Its own copy: the next listener hears what was sent
    }

    [On<Rung>, Local]
    void HearVerified([Verified] Rung e) => HeardVerified += e.Count;

    [On<Rung>, Local]
    void HearBare() => Bare++;

    [On<Called>, Local]
    async PurrTask HearTask(Called e)
    {
        await default(PurrTask);
        Went += e.Count;
    }

    // Each listener has a list of its own
    [On<Listed>, Local]
    void HearList(Listed e)
    {
        e.Numbers.Add(1);
        Length = e.Numbers.Count;
    }
}
