using PurrNet.Cheetah;
using UnityEngine;

// Sets its body's speed and turn, once at `when` or each tick from then on
public class Spinner2D : SimulatedIdentity
{
    public Vector2 speed;
    public float spin;
    public int when = 1, ticks;
    public bool always;
    PurrRigidbody2D body;

    void Awake() { body = GetComponent<PurrRigidbody2D>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks != when && !(always && ticks > when)) return;
        body.linearVelocity = speed;
        body.angularVelocity = spin;
    }
}
