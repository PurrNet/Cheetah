using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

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
