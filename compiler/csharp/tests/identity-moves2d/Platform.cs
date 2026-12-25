// A moving platform as Unity's tutorials write one in 2D: a kinematic Rigidbody2D sent along with MovePosition in
// FixedUpdate, which goes there over the step, so what rides it goes with it. From its tenth tick to its sixty-ninth
// it's sent 5 cm along x a tick (2.5 m/s), from -8 to -5; then it's sent nowhere, and stays. Where it is, and how fast,
// are kept each tick, before it's sent.

using PurrNet.Cheetah;
using UnityEngine;

public class Platform : SimulatedIdentity
{
    public int ticks;
    public Vector2 place, speed;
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
        speed = rb.linearVelocity;
        if (ticks >= 10 && ticks < 70)
            rb.MovePosition(rb.position + Vector2.right * 0.05f);
    }
}
