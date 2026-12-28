using System;
using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

public partial class Dog : SimulatedIdentity
{
    public Cooldown Bark;
    public Slot<int> Bone;
    public Leash Leash;
    public Alarm Alarm;
    public int Pulled;
    public int Barks;
    public SimulatedIdentity Near;
    public List<SimulatedIdentity> Met = new();

    [On<Events.EarlySpawned>]
    void Begin()
    {
        Alarm.Rung = () => Barks++;
    }

    [Simulate]
    void Step()
    {
        Bark.Tick();
        if (Bark.Use()) Bone.Set(3);
        Leash.Tick(this);
        Alarm.Tick(() => Pulled = 0);
        Near = this;
        Met.Add(Near);
        Look(Near);
    }

    // A player's machine sends one: the entity the node shows
    [Command, WithOwnership]
    public void Follow(SimulatedIdentity whom)
    {
        Near = whom;
        if (whom != null) whom.Position += Vector3.Up;
    }

    void Look(SimulatedIdentity at) => Barks += at.Position.Y > 1f ? 1 : 0;
}
