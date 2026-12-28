using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// Structs with methods that several scripts share: each one's fields are the match's wherever the struct is held
[Serializable]
public struct Cooldown
{
    public float length;
    public float left;

    public bool Ready => left <= 0f;

    public void Tick()
    {
        if (left > 0f) left -= Match.deltaTime;
    }

    public bool Use()
    {
        if (!Ready) return false;
        left = length;
        return true;
    }
}

// What a generic one's method writes is a write of the field that holds it
[Serializable]
public struct Slot<T> where T : struct
{
    public T value;
    public int sets;

    public void Set(T next)
    {
        value = next;
        sets++;
    }
}

// One that holds others, and is handed the object it's on, of whatever class
[Serializable]
public struct Leash
{
    public Cooldown pull;
    public SimulatedIdentity last;
    public GameObject held;
    public Vector3 home;
    public int pulls;

    public void Tick(SimulatedIdentity owner)
    {
        pull.Tick();
        if (!pull.Use()) return;
        pulls++;
        last = owner;
        held = owner.gameObject;
        if (pulls == 1) home = owner.transform.position;
        owner.transform.position = Vector3.MoveTowards(owner.transform.position, home, 1f); // expect: PCS0903
        if (owner is Dog dog) dog.pulled++; // expect: PCS0905
        if (owner.TryGetComponent(out Cat cat)) cat.anger++; // expect: PCS0905
        if (pulls > 9) owner.entity.Send(new Pulled { by = last });
    }

    public void Drop(GameObject what)
    {
        if (what != null) UnityEngine.Object.Destroy(what);
        if (last != null) UnityEngine.Object.Destroy(last.gameObject);
    }
}

// One that is handed what to do, and one that keeps it
[Serializable]
public struct Alarm
{
    public float left;
    public Action rung;
    public Func<int, int> louder;

    public void Tick(Action done)
    {
        left -= Match.deltaTime;
        if (left > 0f) return;
        left = 1f;
        done(); // expect: PCS0936
        rung?.Invoke(); // expect: PCS0936
    }
}

public struct Pulled : IEvent
{
    public SimulatedIdentity by;
}
