using PurrNet.Cheetah;
using UnityEngine;

// Turns a body's object off at tick 20, and on again at 40 with another speed and spin
public class Waker2D : SimulatedIdentity
{
    public PurrRigidbody2D body;
    public Vector2 push;
    public float turn;
    public int ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == 20) body.gameObject.SetActive(false);
        if (ticks != 40) return;
        body.gameObject.SetActive(true);
        body.linearVelocity = push;
        body.angularVelocity = turn;
    }
}
