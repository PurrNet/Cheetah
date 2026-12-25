using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// A registry: the class adds itself as it appears and removes itself as it goes, in Unity's own messages, which stay
// plain C# (each machine's list holds the objects it shows). To the simulation the list is every entity with a Creep.
public class Creep : SimulatedIdentity
{
    public static List<Creep> All = new List<Creep>();

    public int health = 10;
    public int bounty = 25;
    public Vector3 at;

    void OnEnable()
    {
        All.Add(this);
    }

    void OnDisable()
    {
        All.Remove(this);
    }

    // Another class's statics, changed by each entity: the method takes the singleton `mut`
    [Simulate]
    void Tick()
    {
        at = transform.localPosition;
        if (health > 0) return;
        Bank.Money += bounty;
        Bank.Lives -= 1;
        Destroy(gameObject);
    }

    public bool IsDead() => health <= 0;

    // Called through a reference: the statics are no entity's, and the caller passes them on
    public void Reward()
    {
        Bank.Pay(bounty);
        health = 0;
    }
}
