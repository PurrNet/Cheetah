using PurrNet.Cheetah;
using UnityEngine;

// Pushes its own body in its own directions, and at a point of the world
public class RelativePusher2D : SimulatedIdentity
{
    public Vector2 relative, hit, at;
    public int when = 10, ticks;
    PurrRigidbody2D body;

    void Awake() { body = GetComponent<PurrRigidbody2D>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks != when) return;
        body.AddRelativeForce(relative, ForceMode2D.Impulse);
        body.AddForceAtPosition(hit, at, ForceMode2D.Impulse);
    }
}
