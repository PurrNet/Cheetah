// The Rigidbody2D of an object this code has just spawned: `Instantiate(prefab).GetComponent<PurrRigidbody2D>()` is its body at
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
    public PurrRigidbody2D puck;
    [Simulate]
    void Place()
    {
        if (ticks != 0) return;
        var spawnedPuck = Instantiate(puckPrefab, new Vector3(1, 2, 3), Quaternion.identity);
        puck = spawnedPuck.GetComponent<PurrRigidbody2D>();
        puck.bodyType = RigidbodyType2D.Kinematic; // expect: PCS0938
    }

    // What was set is there to read, and where it is, before the object is in the match
    public PurrRigidbody2D shot;
    public float weighs;
    public Vector2 flies, starts, moved;
    [Simulate]
    void Shoot()
    {
        if (ticks != 0) return;
        var made = Instantiate(puckPrefab, new Vector3(0, 10, 0), Quaternion.identity);
        shot = made.GetComponent<PurrRigidbody2D>();
        starts = shot.position; // expect: PCS0938
        shot.gravityScale = 0;
        shot.mass = 4;
        shot.mass *= 2;
        shot.linearVelocity = new Vector2(3, 0);
        shot.linearVelocity += Vector2.up;
        weighs = shot.mass;
        flies = shot.linearVelocity;
        made.transform.position = new Vector3(0, 20, 0); // expect: PCS0903
        moved = shot.position;
    }

    // A push goes by the mass it has by then, in the step after
    public PurrRigidbody2D pushed;
    [Simulate]
    void Push()
    {
        if (ticks != 0) return;
        pushed = Instantiate(puckPrefab, new Vector3(0, 30, 0), Quaternion.identity).GetComponent<PurrRigidbody2D>();
        pushed.gravityScale = 0;
        pushed.AddForce(new Vector2(8, 0), ForceMode2D.Impulse); // expect: PCS0938
        pushed.mass = 4;
    }

    // What has a body and what hasn't, on it and under it
    public bool has, postHas, postIs;
    public PurrRigidbody2D blade;
    public Vector2 bladeAt;
    [Simulate]
    void Ask()
    {
        if (ticks != 0) return;
        var made = Instantiate(puckPrefab, new Vector3(0, 40, 0), Quaternion.identity);
        has = made.TryGetComponent(out PurrRigidbody2D body);
        if (has) body.bodyType = RigidbodyType2D.Kinematic;
        blade = made.transform.GetChild(0).GetComponent<PurrRigidbody2D>();
        bladeAt = blade.position; // expect: PCS0938
        var post = Instantiate(postPrefab);
        postHas = post.TryGetComponent(out PurrRigidbody2D _);
        postIs = post.GetComponent<PurrRigidbody2D>() != null;
    }

    // A field of its own script set after the body's, and through the field that keeps it
    public Puck named, kept;
    [Simulate]
    void Name()
    {
        if (ticks != 0) return;
        var made = Instantiate(puckPrefab, new Vector3(0, 50, 0), Quaternion.identity);
        made.GetComponent<PurrRigidbody2D>().bodyType = RigidbodyType2D.Kinematic; // expect: PCS0938
        made.health = 50; // expect: PCS0906
        named = made;
        var other = Instantiate(puckPrefab, new Vector3(0, 60, 0), Quaternion.identity);
        kept = other;
        kept.GetComponent<PurrRigidbody2D>().bodyType = RigidbodyType2D.Kinematic; // expect: PCS0938
        kept.health = 60; // expect: PCS0906
    }

    // Handed to a method of the code's own, as one just spawned or any other
    public PurrRigidbody2D handed;
    [Simulate]
    void Hand()
    {
        if (ticks != 0) return;
        handed = Instantiate(puckPrefab, new Vector3(0, 70, 0), Quaternion.identity).GetComponent<PurrRigidbody2D>();
        Launch(handed, 5);
    }

    void Launch(PurrRigidbody2D body, float speed)
    {
        body.gravityScale = 0; // expect: PCS0938
        body.linearVelocity = Vector2.right * speed;
    }

    // What the Instantiate alone can't be told: a speed and then kinematic (Unity's 2D one keeps its speed), a value worked out by code, and a
    // line through another name of the body's
    public PurrRigidbody2D stopped;
    [Simulate]
    void Stop()
    {
        if (ticks != 0) return;
        var made = Instantiate(puckPrefab, new Vector3(0, 90, 0), Quaternion.identity).GetComponent<PurrRigidbody2D>();
        made.linearVelocity = Vector2.up;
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
        var body = made.GetComponent<PurrRigidbody2D>();
        body.bodyType = RigidbodyType2D.Kinematic; // expect: PCS0938
        yield return new WaitForFixedUpdate();
        waited = made.woke; // expect: PCS0938
        still = body.bodyType == RigidbodyType2D.Kinematic;
        made.health -= 5;
        read = made.health;
    }
}
