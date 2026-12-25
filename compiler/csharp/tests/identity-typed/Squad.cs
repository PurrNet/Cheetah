using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using Transform = UnityEngine.Transform;

public class Squad : SimulatedIdentity
{
    public Enemy leader;                                            // Entity<Enemy>
    public Enemy strongest;
    public Enemy fake;                                              // Set to an entity that has no Enemy (Rules.Setup)
    public Body heavy;                                              // Entity<Body>
    public List<Enemy> members = new List<Enemy>();                 // List<Entity<Enemy>>
    [Length(2)] public Enemy[] guards;                              // Entity<Enemy>[2]
    public Dictionary<int, Enemy> byLane = new Dictionary<int, Enemy>();    // Map<int, Entity<Enemy>>
    public Dictionary<Enemy, int> hits = new Dictionary<Enemy, int>();      // Map<Entity, int>: a key is the handle alone
    public HashSet<Enemy> seen = new HashSet<Enemy>();              // Set<Entity>: and so is a set's element
    public Pairing pair;
    public GameObject spot;                                         // A GameObject and a Transform are a plain Entity
    public Transform anchor;
    public int total;

    // ---- An entity taken for a class: said where what names it doesn't say so ----

    // Another class's reference, a GameObject, a Transform and what is above the entity are said to be an Enemy; a
    // reference of the class itself already is one
    [Simulate]
    void Takes()
    {
        leader = heavy.GetComponent<Enemy>();
        strongest = spot.GetComponent<Enemy>();
        guards[0] = anchor.GetComponent<Enemy>();
        guards[1] = leader.GetComponent<Enemy>();
        pair.first = transform.parent.GetComponent<Enemy>();
        pair.second = GetComponentInParent<Enemy>();
    }

    // ---- Kept: a local, a parameter, a result, an element ----

    [Simulate]
    void Keeps()
    {
        var best = Stronger(leader, strongest);
        Enemy other = best == leader ? strongest : leader;
        members.Clear();
        members.Add(best);
        members.Add(other);
        byLane[0] = best;
        strongest = byLane[0];
        leader = null;
        leader = members[0];
    }

    // A parameter tested against null is a reference, and what the method gives is one
    public static Enemy Stronger(Enemy a, Enemy b)
    {
        if (a == null) return b;
        if (b == null) return a;
        return a.health >= b.health ? a : b;
    }

    // A set's element and a map's key are read out as the plain Entity they are kept as, and said to be an Enemy
    // where one is asked
    [Simulate]
    void Marks()
    {
        seen.Add(leader);
        if (seen.Contains(strongest)) hits[strongest] = 1;
        foreach (var marked in seen)
        {
            total += marked.health; // expect: PCS0938
            strongest = marked;
        }
    }

    // A row of a loop over FindAll: its entity is known to be an Enemy
    [Simulate]
    void Finds()
    {
        foreach (var enemy in FindAll<Enemy>())
        {
            if (enemy.health > total) leader = enemy;
        }
    }

    // ---- Through the reference: an entity with no Enemy is no entity ----

    // `fake` names an entity that has a Body and no Enemy: C# would have null for it, and here every read through it
    // finds nothing, the Body it does have too
    [Simulate]
    void Reads()
    {
        total = 0;
        if (fake != null) total += 100;
        total += fake.health; // expect: PCS0938
        total += fake.GetComponent<Body>().mass; // expect: PCS0938
        total += leader.GetComponent<Body>().mass; // expect: PCS0938
        if (leader.TryGetComponent(out Body body)) total += body.mass;
    }

    // Destroy through the reference destroys an Enemy, and nothing that isn't one
    [Simulate]
    void Clears()
    {
        if (total > 1000) Destroy(fake.gameObject); // expect: PCS0938
    }

    [Command]
    public void Follow(Enemy who, [Sender] PlayerID sender = default)
    {
        leader = who;
    }
}
