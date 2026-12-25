using PurrNet.Cheetah;
using UnityEngine;

public class Enemy : SimulatedIdentity, IHittable
{
    public int hp;
    public int hits;
    public float peak;

    // Its own, every tick: the highest it has been
    [Simulate]
    void Rise() => peak = Mathf.Max(peak, Ground());

    // Called by others: what gets past its Armor, another component of its own object, is taken off and knocks it up
    public void TakeDamage(int amount)
    {
        var armor = GetComponent<Armor>();
        int through = amount - armor.value;
        hp -= through;
        hits += 1;
        transform.localPosition += new Vector3(0, through, 0);
    }

    // Reads its own transform alone: its callers read the other entity's
    public float Height() => transform.localPosition.y;

    // ...and its place in the world, for itself and for others
    public float Ground() => transform.position.y;

    // A property that reads another component of its object
    public int Guard => GetComponent<Armor>().value * 10 + GetComponent<Armor>().worn;

    // The interface's: a method of its own that reaches more
    public void Hit(int n) => TakeDamage(n * 2);

    // Changes nothing of its class's own: its transform and its Armor
    public void Mark()
    {
        transform.localPosition += new Vector3(0, 0, 1);
        GetComponent<Armor>().worn += 1;
    }
}
