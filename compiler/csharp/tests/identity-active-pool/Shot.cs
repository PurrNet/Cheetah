using PurrNet.Cheetah;
using UnityEngine;

// Counts what Unity sends it
public class Shot : SimulatedIdentity
{
    public int speed, awakes, enables, disables, starts, updates;

    [On<Events.EarlySpawned>] void OnEarlySpawned(Events.EarlySpawned e) => awakes += 1;
    [On<Events.Enabled>] void OnEnabled(Events.Enabled e) => enables += 1;
    [On<Events.Disabled>] void OnDisabled(Events.Disabled e) => disables += 1;
    [On<Events.Spawned>] void OnSpawned(Events.Spawned e) => starts += 1;
    [Simulate] public void OnTick() => updates += 1;
}
