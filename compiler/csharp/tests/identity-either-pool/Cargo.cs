using PurrNet.Cheetah;
using UnityEngine;

// What the pool and the lamp are made of: counts what Unity sends it
public class Cargo : SimulatedIdentity
{
    public int awakes, starts;

    [On<Events.EarlySpawned>] void OnEarlySpawned(Events.EarlySpawned e) => awakes += 1;
    [On<Events.Spawned>] void OnSpawned(Events.Spawned e) => starts += 1;
}
