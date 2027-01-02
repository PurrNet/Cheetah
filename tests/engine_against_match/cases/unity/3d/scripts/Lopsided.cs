using PurrNet.Cheetah;
using UnityEngine;

// A body whose weight isn't about its middle, given a speed and a spin in its first tick. At tick 20 its colliders change, and
// at 40 they're as they were: 1 its part's collider is off, 2 its part's object is, 3 its own is another size, elsewhere
public class Lopsided : SimulatedIdentity
{
    public Vector3 push, turn;
    public GameObject part;
    public int how, ticks;
    public Vector3 speed, spin, center, worldCenter, pointSpeed;
    public float mass;
    PurrRigidbody body;
    BoxCollider box;

    void Awake() { body = GetComponent<PurrRigidbody>(); box = GetComponent<BoxCollider>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == 1) { body.linearVelocity = push; body.angularVelocity = turn; }
        if (ticks == 20 || ticks == 40)
        {
            if (how == 1) part.GetComponent<Collider>().enabled = ticks == 40;
            if (how == 2) part.SetActive(ticks == 40);
            if (how == 3) { box.size = ticks == 40 ? Vector3.one : new Vector3(3, 1, 1); box.center = ticks == 40 ? Vector3.zero : new Vector3(-1, 0, 0); }
        }
        speed = body.linearVelocity;
        spin = body.angularVelocity;
        center = body.centerOfMass;
        worldCenter = body.worldCenterOfMass;
        pointSpeed = body.GetPointVelocity(transform.position + Vector3.right);
        mass = body.mass;
    }
}
