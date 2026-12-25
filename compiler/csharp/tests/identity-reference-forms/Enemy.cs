using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Enemy : SimulatedIdentity
{
    public int health = 10;
    public int armor;
    public Enemy next;                  // A reference to one of its own kind
    public Vector3 aim;

    // What other identities call through a reference: each is handed that entity's Enemy
    public bool IsDead() => health <= 0;
    public int Left(int after) => health - after;
    public void Hit(int damage) => health -= damage > armor ? damage - armor : 0;

    // `this` as a value is the entity
    [Simulate]
    void Close()
    {
        if (next == null) next = this; // expect: PCS0902
    }

    // A method of Enemy that changes another entity's Enemy: the other may be the one another thread runs this for
    [Simulate]
    void Infect()
    {
        if (health > 5) return;
        next.health -= 1; // expect: PCS0906 PCS0938
    }

    // The same, read as the tick started and sent: every thread
    [Simulate]
    void Warn()
    {
        if (next.Previous() != null && next.Previous().health < health) next.entity.Send(new Shot { victim = this, damage = 1 });
    }

    // A reference in an event's field
    [On<Shot>]
    void Hurt(Shot shot)
    {
        health -= shot.damage;
        if (shot.victim != this) shot.victim.armor = 0;     // A handler runs for one entity at a time: no hint // expect: PCS0938
    }

    [Command]
    public void Stun([Sender] PlayerID sender = default) => armor = 0;
}
