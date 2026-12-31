using PurrNet.Cheetah;
using UnityEngine;

// A top-down character: MovePosition each tick, turned to its way by Atan2
public class TopDown2D : SimulatedIdentity
{
    public Vector2 way = new Vector2(1, 0.5f);
    public float speed = 4;
    PurrRigidbody2D rb;

    void Awake() { rb = GetComponent<PurrRigidbody2D>(); }

    [Simulate]
    void FixedUpdate()
    {
        rb.MovePosition(rb.position + way.normalized * speed * Match.deltaTime);
        rb.rotation = Mathf.Atan2(way.y, way.x) * Mathf.Rad2Deg;
    }
}
