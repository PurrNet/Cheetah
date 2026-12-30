using PurrNet.Cheetah;
using UnityEngine;

// An enemy that walks to a ledge's end or a wall and turns round, by a ray ahead of its feet
public class Patroller2D : SimulatedIdentity
{
    public float speed = 2;
    public int turns, wait;
    PurrRigidbody2D rb;

    void Awake() { rb = GetComponent<PurrRigidbody2D>(); }

    [Simulate]
    void FixedUpdate()
    {
        if (--wait > 0) return;
        Vector2 ahead = (Vector2)transform.position + Vector2.right * Mathf.Sign(speed) * 0.7f;
        bool ground = Physics2D.Raycast(ahead, Vector2.down, 1);
        bool wall = Physics2D.OverlapPoint(ahead);
        if (!ground || wall) { speed = -speed; turns++; }
        rb.linearVelocity = new Vector2(speed, rb.linearVelocity.y);
    }
}
