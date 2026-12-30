// A prefab held by a component of its root's: `public PurrRigidbody puckPrefab;`. Unity's Instantiate makes the whole
// prefab from it and gives the new object's component, so it is the body, the agent or the collider at once, with no
// GetComponent after.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Rink : SimulatedIdentity
{
    public PurrRigidbody puckPrefab;
    public PurrRigidbody[] spares;
    public PurrRigidbody2D discPrefab;
    public BoxCollider cratePrefab;
    public PurrNavMeshAgent wolfPrefab;
    public int ticks;

    // Kept, and changed, as what GetComponent gives is
    public PurrRigidbody puck;
    [Simulate]
    void Place()
    {
        if (ticks != 0) return;
        puck = Instantiate(puckPrefab, new Vector3(1, 2, 3), Quaternion.identity);
        puck.isKinematic = true;
    }

    // A speed and a push on the lines after, and the object it is on by any of its names
    public PurrRigidbody shot;
    public Vector3 starts;
    public GameObject whole;
    [Simulate]
    void Shoot()
    {
        if (ticks != 0) return;
        PurrRigidbody made = Instantiate(puckPrefab, new Vector3(0, 10, 0), Quaternion.identity);
        made.useGravity = false;
        made.linearVelocity = new Vector3(3, 0, 0);
        made.AddForce(Vector3.up, ForceMode.VelocityChange);
        starts = made.position;
        made.GetComponent<Puck>().health = 50; // expect: PCS0906
        shot = made;
        whole = made.gameObject;
    }

    // Asked whether there is one, picked from a list and handed on
    public List<PurrRigidbody> thrown = new List<PurrRigidbody>();
    [Simulate]
    void Pick()
    {
        if (ticks != 0 || puckPrefab == null) return;
        foreach (var spare in spares) Throw(spare, thrown.Count);
        Throw(ticks == 0 ? puckPrefab : spares[0], 10);
    }

    void Throw(PurrRigidbody prefab, float speed)
    {
        var made = Instantiate(prefab, transform.position, Quaternion.identity);
        made.linearVelocity = Vector3.forward * speed;
        thrown.Add(made);
    }

    // Put under another, and on a line of its own
    [Simulate]
    void Under()
    {
        if (ticks != 0) return;
        Instantiate(puckPrefab, transform);
        Instantiate(puckPrefab).mass = 7;
    }

    public PurrRigidbody2D disc;
    [Simulate]
    void Slide()
    {
        if (ticks != 0) return;
        disc = Instantiate(discPrefab, new Vector3(4, 5, 0), Quaternion.identity);
        disc.gravityScale = 0;
        disc.linearVelocity = Vector2.right;
    }

    public PurrNavMeshAgent wolf;
    [Simulate]
    void Send()
    {
        if (ticks != 0) return;
        wolf = Instantiate(wolfPrefab, new Vector3(0, 0, 9), Quaternion.identity);
        wolf.speed = 6;
        wolf.SetDestination(transform.position);
    }

    public BoxCollider crate;
    public Vector3 crateAt;
    [Simulate]
    void Stack()
    {
        if (ticks != 0) return;
        crate = Instantiate(cratePrefab, new Vector3(0, 0, 20), Quaternion.identity);
        crate.size = new Vector3(2, 2, 2);
        crateAt = crate.transform.position;
    }

    [Simulate]
    void Count() => ticks += 1;
}
