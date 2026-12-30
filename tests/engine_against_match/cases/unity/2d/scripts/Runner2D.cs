using PurrNet.Cheetah;
using UnityEngine;

// The platformer hero of every tutorial: velocity set along x, a jump where a circle under its feet finds the ground
public class Runner2D : SimulatedIdentity
{
    public float speed = 5, jump = 7, feet = 0.55f;
    public int jumpAt = 40, stopAt = 100000, ticks;
    public bool grounded;
    public LayerMask ground = -1;
    PurrRigidbody2D rb;

    void Awake() { rb = GetComponent<PurrRigidbody2D>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        grounded = Physics2D.OverlapCircle((Vector2)transform.position + Vector2.down * feet, 0.1f, ground);
        rb.linearVelocity = new Vector2(ticks < stopAt ? speed : 0, rb.linearVelocity.y);
        if (ticks == jumpAt && grounded) rb.AddForce(Vector2.up * jump, ForceMode2D.Impulse);
    }
}
