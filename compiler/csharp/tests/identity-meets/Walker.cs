using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// A walker is in the list its class keeps of every one there is (a registry, step 3b: no list is kept), and the two
// of hp above 1 have the tag "Enemy". The third destroys itself in its fourth tick, while the watch's loops wait.
public class Walker : SimulatedIdentity
{
    public static List<Walker> All = new List<Walker>();
    public int hp;
    public int age;
    public int enemyTicks;
    public int served;

    void OnEnable() { All.Add(this); }
    void OnDisable() { All.Remove(this); }

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        if (hp > 1) gameObject.tag = "Enemy";
    }

    // A property that asks the entity's tag, and one that reads another class's static: each is a function handed
    // what it reaches (step 3c's getters), the entity for the tag and the stall's statics with the World
    public bool IsEnemy => CompareTag("Enemy");
    public bool Served => Stall.Only != null && Stall.Only.paid > 0;

    [Simulate] public void OnTick()
    {
        age++;
        if (IsEnemy) enemyTicks++;
        if (Served) served++;
        if (hp == 3 && age == 4) Destroy(gameObject);
    }
}
