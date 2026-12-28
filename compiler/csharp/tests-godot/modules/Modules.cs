using System;
using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

public struct Main : IScene { }

// Structs with methods that several scripts share
public struct Cooldown
{
    public float Length;
    public float Left;

    public bool Ready => Left <= 0f;

    public void Tick()
    {
        if (Left > 0f) Left -= Match.DeltaTime;
    }

    public bool Use()
    {
        if (!Ready) return false;
        Left = Length;
        return true;
    }
}

public struct Slot<T> where T : struct
{
    public T Value;

    public void Set(T next) => Value = next;
}

// Handed the node it's on, of whatever class
public struct Leash
{
    public Cooldown Pull;
    public SimulatedIdentity Last;
    public Vector3 Home;
    public int Pulls;

    public void Tick(SimulatedIdentity owner)
    {
        Pull.Tick();
        if (!Pull.Use()) return;
        Last = owner;
        if (++Pulls == 1) Home = owner.GlobalPosition;
        owner.Position += Vector3.Up;
        if (owner is Dog dog) dog.Pulled++; // expect: PCS0905
        if (Pulls > 9) owner.QueueFree();
    }
}

public struct Alarm
{
    public float Left;
    public Action Rung;

    public void Tick(Action done)
    {
        Left -= Match.DeltaTime;
        if (Left > 0f) return;
        Left = 1f;
        done(); // expect: PCS0936
        Rung?.Invoke(); // expect: PCS0936
    }
}
