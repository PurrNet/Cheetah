using PurrNet.Cheetah;
using UnityEngine;

// Picks a thing up into its hand, carries it and lays it down
public class Holder : SimulatedIdentity
{
    public Transform hand;
    public PurrRigidbody thing;
    public float speed = 2;
    public int ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        transform.Translate(Vector3.right * speed * Match.deltaTime);
        transform.Rotate(0, 60 * Match.deltaTime, 0);
        if (ticks == 20)
        {
            thing.isKinematic = true;
            thing.transform.SetParent(hand);
            thing.transform.localPosition = Vector3.zero;
        }
        if (ticks == 60)
        {
            thing.transform.SetParent(null);
            thing.isKinematic = false;
            thing.linearVelocity = transform.forward * 4 + Vector3.up * 2;
        }
    }
}
