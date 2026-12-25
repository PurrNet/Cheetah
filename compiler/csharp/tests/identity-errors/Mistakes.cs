// What the simulated identity spelling refuses, as a Unity developer would write it. A line ending in an expect
// comment must get that diagnostic, and no other line any: each message says what to write instead. The hints
// (PCS09xx) are no errors: the code lowers, and they say what it costs.

using System.Collections;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public struct Hit : IEvent { public int damage; }
public struct Main : IScene { }
public struct Score : ISingleton { public int points; }
public struct Armor : IComponent { public int plates; }
public interface IDamageable { }

public class Body : SimulatedIdentity, IDamageable
{
    public Vector3 velocity;
    public float mass = 1;

    // Reaches its entity's Transform: more than a row's own fields
    public void Shove(float by) => transform.localPosition += velocity * by / mass;

    // Its place in the world, and a move that gives a value (Reaches.cs)
    public float Up() => transform.position.y;

    public float Lift(float by)
    {
        transform.localPosition += Vector3.up * by;
        return transform.localPosition.y;
    }

    [Command]
    public void Stop([Sender] PlayerID sender = default) => velocity = Vector3.zero;
}

public struct BodyRow : IRow
{
    public Entity entity;
    public Body body;
}

// ---- What a class is: one component, known by name, which nothing constructs (classes under classes:
// identity-inherit, identity-inherit-errors) ----

public class Slot<T> : SimulatedIdentity { } // expect: PCS0500

// ---- Its methods ----

public class Loose
{
    [Simulate]
    void Run(ref Armor armor) => armor.plates += 1; // expect: PCS0011
}

// ---- The components of its entity ----

// ---- Another entity's, through one of its identities ----

public static class Others
{
    // A method that reaches its entity's transform, called for a row's entity (Reaches.cs has the rest)
    [Simulate]
    static void Each(Query<BodyRow> bodies)
    {
        foreach (var row in bodies) row.body.Shove(1); // expect: PCS0522
    }

    // Helpers a reference is handed to: one that reads the fields of what it is handed, one that changes them
    public static int Weigh(Body body) => (int)body.mass;

    public static int Drain(Shield shield)
    {
        shield.left -= 1;
        return shield.left;
    }
}

// ---- transform: what Purr's Transform has, in Unity's names ----

// ---- Time: the tick's clock, and nothing of this machine's ----

// ---- Unity's ways of running code later and finding objects ----

// ---- Where entities are made ----

// ---- Plain C#: Unity's messages, which the simulation never runs ----

// ---- What Purr hands a method, where there is no method ----

public static class Rules
{
    public static float Step(float speed) => speed * Match.deltaTime;
}

public struct Money
{
    public float cents;

    public float Earned => cents * Match.deltaTime; // expect: PCS0516
    public float Grown => Rules.Step(cents); // expect: PCS0521
}

public struct Purse : ISingleton
{
    public Money money;
    public float total;
}

public static class Bank
{
    [Simulate]
    static void Count(ref Purse purse) => purse.total = purse.money.Earned + purse.money.Grown;
}
