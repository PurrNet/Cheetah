using PurrNet.Cheetah;
using UnityEngine;

// A body whose weight isn't about its middle, given a speed and a spin in its first tick. At tick 20 its colliders change, and
// at 40 they're as they were: 1 its part's collider is off, 2 its part's object is, 3 its own is another size, elsewhere
public class Lopsided2D : SimulatedIdentity
{
    public Vector2 push;
    public float turn;
    public GameObject part;
    public int how, ticks;
    public Vector2 speed, center, worldCenter, pointSpeed;
    public float spin, mass;
    PurrRigidbody2D body;
    BoxCollider2D box;

    void Awake() { body = GetComponent<PurrRigidbody2D>(); box = GetComponent<BoxCollider2D>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == 1) { body.linearVelocity = push; body.angularVelocity = turn; }
        if (ticks == 20 || ticks == 40)
        {
            if (how == 1) part.GetComponent<Collider2D>().enabled = ticks == 40;
            if (how == 2) part.SetActive(ticks == 40);
            if (how == 3) { box.size = ticks == 40 ? Vector2.one : new Vector2(3, 1); box.offset = ticks == 40 ? Vector2.zero : new Vector2(-1, 0); }
        }
        speed = body.linearVelocity;
        spin = body.angularVelocity;
        center = body.centerOfMass;
        worldCenter = body.worldCenterOfMass;
        pointSpeed = body.GetPointVelocity(transform.position + Vector3.right);
        mass = body.mass;
    }
}
