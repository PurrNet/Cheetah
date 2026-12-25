// What is there each tick, counted before the Spawner makes more (this file is before the Spawner's, so its method
// runs first: Lowerer.Order). What a tick makes is there from the next.

using PurrNet.Cheetah;
using UnityEngine;

public class Probe : SimulatedIdentity
{
    public int ticks;
    public int enemies, health, ranks, led, under, woke, started, tiers;
    public float x;
    public int crates, weight;

    [Simulate]
    void Count()
    {
        ticks++;
        enemies = 0;
        health = 0;
        ranks = 0;
        led = 0;
        under = 0;
        woke = 0;
        started = 0;
        tiers = 0;
        x = 0;
        foreach (var enemy in FindAll<Enemy>())
        {
            enemies++;
            health += enemy.health;
            ranks += enemy.rank;
            woke += enemy.woke;
            started += enemy.started;
            tiers += enemy.tier;
            if (enemy.leader != null) led++;
            if (enemy.transform.parent == transform) under++;
            x += enemy.transform.position.x;
        }
        crates = 0;
        weight = 0;
        foreach (var crate in FindAll<Crate>())
        {
            crates++;
            weight += crate.weight;
        }
    }
}
