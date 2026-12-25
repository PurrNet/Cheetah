using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Ghost : SimulatedIdentity
{
    public static readonly List<Ghost> All = new List<Ghost>();
    public static int Alive => All.Count;         // read as its expression, where it is read
    public int seen;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned() => All.Add(this);   // the simulation's. Nothing is written for either
    [On<Events.Destroyed>]
    void OnDestroyed() => All.Remove(this);

    // system (mut Ghost ghost, query (with Ghost) everyGhost, mut World world, HauntStatics hauntStatics): on one thread, the call at the one the static names
    [Simulate]
    public void OnTick()
    {
        seen = Alive;                             // ghost.seen = CountOfGhost(everyGhost);
        Haunt.Instance?.Scare(seen);              // Haunt_Scare(ghost.seen) at Maybe(hauntStatics.Instance);
    }
}
