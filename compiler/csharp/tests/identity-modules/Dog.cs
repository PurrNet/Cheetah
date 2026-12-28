using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Dog : SimulatedIdentity
{
    public Cooldown bark;
    public Cooldown[] tricks = new Cooldown[3];
    public Slot<int> bone;
    public Slot<Vector3> nose;
    public Leash leash;
    public Alarm alarm;
    public int pulled;
    public int barks;
    public SimulatedIdentity near;
    public List<SimulatedIdentity> met = new List<SimulatedIdentity>();

    [On<Events.EarlySpawned>]
    void Begin()
    {
        alarm.rung = () => barks++;
    }

    [Simulate]
    void Step()
    {
        bark.Tick();
        for (int i = 0; i < tricks.Length; i++)
        {
            tricks[i].Tick();
            if (tricks[i].Use()) bone.Set(i);
        }
        nose.Set(transform.position);
        leash.Tick(this);
        alarm.Tick(() => pulled = 0);
        Twice(() => barks++);
        if (near is Dog other && other != this) other.bone.Set(4); // expect: PCS0906
        SimulatedIdentity first = First();
        if (first != null && first.transform.position.y > 2f) near = null;
        foreach (var one in met)
            if (one != null) one.transform.position += Vector3.up; // expect: PCS0903
    }

    [On<Pulled>]
    void OnPulled(Pulled told)
    {
        near = told.by;
        if (near != null && !met.Contains(near)) met.Add(near);
        leash.Drop(gameObject);
    }

    SimulatedIdentity First() => met.Count > 0 ? met[0] : null;

    // A player's machine sends one: the entity the object shows
    [Command, WithOwnership]
    public void Follow(SimulatedIdentity whom, GameObject thrown)
    {
        near = whom;
        leash.held = thrown;
        if (whom != null) whom.transform.position += Vector3.up;
        if (thrown != null) thrown.transform.position += Vector3.up;
    }

    // A method of its own takes one too
    void Twice(Action what)
    {
        what(); // expect: PCS0936
        what(); // expect: PCS0936
    }
}
