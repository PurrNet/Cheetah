// A Rigidbody2D kept in a private field in Start, as a falling platform keeps one, which Start makes Kinematic: it
// waits where it is, though gravity pulls, until its fifth tick makes it Dynamic, and it falls (10 meters a second
// squared, a fiftieth of a second a tick) until its tenth makes it Kinematic again and stops it.

using PurrNet.Cheetah;
using UnityEngine;

public class Faller : SimulatedIdentity
{
    public int ticks;
    public Vector2 waited, fell;
    private PurrRigidbody2D rb;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        rb = GetComponent<PurrRigidbody2D>();
        rb.bodyType = RigidbodyType2D.Kinematic;
    }

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (ticks == 5)
        {
            waited = rb.position;
            rb.bodyType = RigidbodyType2D.Dynamic;
        }
        if (ticks == 10)
        {
            fell = rb.velocity;
            rb.bodyType = RigidbodyType2D.Kinematic;
            rb.velocity = Vector2.zero;
        }
    }
}
