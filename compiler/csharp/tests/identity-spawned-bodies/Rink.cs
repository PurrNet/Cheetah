// The Rigidbody of an object this code has just spawned: `Instantiate(prefab).GetComponent<PurrRigidbody>()` is its body at
// once, as in Unity, kept in a field, read, changed and pushed on the lines after. The object is in the match as the tick
// ends, with what those lines set.

using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Rink : SimulatedIdentity
{
    public Puck puckPrefab;
    public Post postPrefab;
    public int ticks;

    // Held still where it was put, though gravity pulls the prefab: the body is kept, for good
    public PurrRigidbody puck;
    [Simulate]
    void Place()
    {
        if (ticks != 0) return;
        var spawnedPuck = Instantiate(puckPrefab, new Vector3(1, 2, 3), Quaternion.identity);
        puck = spawnedPuck.GetComponent<PurrRigidbody>();
        puck.isKinematic = true;
    }

    // What was set is there to read, and where it is, before the object is in the match
    public PurrRigidbody shot;
    public float weighs;
    public Vector3 flies, starts, moved;
    [Simulate]
    void Shoot()
    {
        if (ticks != 0) return;
        var made = Instantiate(puckPrefab, new Vector3(0, 10, 0), Quaternion.identity);
        shot = made.GetComponent<PurrRigidbody>();
        starts = shot.position; // expect: PCS0938
        shot.useGravity = false;
        shot.mass = 4;
        shot.mass *= 2;
        shot.linearVelocity = new Vector3(3, 0, 0);
        shot.linearVelocity += Vector3.up;
        weighs = shot.mass;
        flies = shot.linearVelocity;
        made.transform.position = new Vector3(0, 20, 0); // expect: PCS0903
        moved = shot.position;
    }

    // A push goes by the mass it has by then, in the step after
    public PurrRigidbody pushed;
    [Simulate]
    void Push()
    {
        if (ticks != 0) return;
        pushed = Instantiate(puckPrefab, new Vector3(0, 30, 0), Quaternion.identity).GetComponent<PurrRigidbody>();
        pushed.useGravity = false;
        pushed.AddForce(new Vector3(8, 0, 0), ForceMode.Impulse); // expect: PCS0938
        pushed.mass = 4;
    }

    // What has a body and what hasn't, on it and under it
    public bool has, postHas, postIs;
    public PurrRigidbody blade;
    public Vector3 bladeAt;
    [Simulate]
    void Ask()
    {
        if (ticks != 0) return;
        var made = Instantiate(puckPrefab, new Vector3(0, 40, 0), Quaternion.identity);
        has = made.TryGetComponent(out PurrRigidbody body);
        if (has) body.isKinematic = true;
        blade = made.transform.GetChild(0).GetComponent<PurrRigidbody>();
        bladeAt = blade.position; // expect: PCS0938
        var post = Instantiate(postPrefab);
        postHas = post.TryGetComponent(out PurrRigidbody _);
        postIs = post.GetComponent<PurrRigidbody>() != null;
    }

    // A field of its own script set after the body's, and through the field that keeps it
    public Puck named, kept;
    [Simulate]
    void Name()
    {
        if (ticks != 0) return;
        var made = Instantiate(puckPrefab, new Vector3(0, 50, 0), Quaternion.identity);
        made.GetComponent<PurrRigidbody>().isKinematic = true;
        made.health = 50;
        named = made;
        var other = Instantiate(puckPrefab, new Vector3(0, 60, 0), Quaternion.identity);
        kept = other;
        kept.GetComponent<PurrRigidbody>().isKinematic = true; // expect: PCS0938
        kept.health = 60; // expect: PCS0906
    }

    // Handed to a method of the code's own, as one just spawned or any other
    public PurrRigidbody handed;
    [Simulate]
    void Hand()
    {
        if (ticks != 0) return;
        handed = Instantiate(puckPrefab, new Vector3(0, 70, 0), Quaternion.identity).GetComponent<PurrRigidbody>();
        Launch(handed, 5);
    }

    void Launch(PurrRigidbody body, float speed)
    {
        body.useGravity = false; // expect: PCS0938
        body.linearVelocity = Vector3.forward * speed;
    }

    // What the Instantiate alone can't be told: a speed and then kinematic (Unity stops it), a value worked out by code, and a
    // line through another name of the body's
    public PurrRigidbody stopped;
    [Simulate]
    void Stop()
    {
        if (ticks != 0) return;
        var made = Instantiate(puckPrefab, new Vector3(0, 90, 0), Quaternion.identity).GetComponent<PurrRigidbody>();
        made.linearVelocity = Vector3.up;
        made.mass = Heavy(2); // expect: PCS0938
        stopped = made;
        stopped.isKinematic = true; // expect: PCS0938
    }

    static float Heavy(float mass) => mass * 2;

    // A coroutine's is one it made until it waits, and any other's after
    public int waited, read;
    public bool still;
    [Simulate]
    void Begin()
    {
        if (ticks == 0) StartCoroutine(Wait()); // expect: PCS0915
        ticks += 1;
    }

    IEnumerator Wait()
    {
        var made = Instantiate(puckPrefab, new Vector3(0, 80, 0), Quaternion.identity);
        made.health = 80;
        var body = made.GetComponent<PurrRigidbody>();
        body.isKinematic = true;
        yield return new WaitForFixedUpdate();
        waited = made.woke; // expect: PCS0938
        still = body.isKinematic; // expect: PCS0938
        made.health -= 5;
        read = made.health;
    }
}
