// A platformer's enemy that dies (the corpus's PatrolEnemy.Die): its collider turned off, written where it's used, as
// Unity's tutorials write it. It stands on the floor until the tick its scene gave it, then falls through it, as Unity's
// body does once nothing holds it up: the floor's touch ends, and no other begins. `enabled` read after says it's off.
// One dies on its tenth tick; the other on its sixtieth, long after its body has gone to sleep on the floor, which
// turning its collider off wakes.

using PurrNet.Cheetah;
using UnityEngine;

public class Dier : SimulatedIdentity
{
    public int dieAt, ticks, touches, partings, diedAt, fellAt;
    public bool dead, onAfter;
    public Vector2 place;
    PurrRigidbody2D rb;

    void Awake()
    {
        rb = GetComponent<PurrRigidbody2D>();
    }

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        place = rb.position;
        if (dead && fellAt == 0 && place.y < -1)
            fellAt = ticks;
        if (ticks == dieAt)
            Die();
    }

    void Die()
    {
        dead = true;
        diedAt = ticks;
        GetComponent<Collider2D>().enabled = false;
        onAfter = GetComponent<Collider2D>().enabled;
    }

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision)
    {
        touches += 1;
    }

    [On<Events.Parted2D>]
    void OnCollisionExit2D(Collision2D collision)
    {
        partings += 1;
    }
}
