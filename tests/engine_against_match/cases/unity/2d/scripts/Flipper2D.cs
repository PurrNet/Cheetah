using PurrNet.Cheetah;
using UnityEngine;

// Turns its character round by a scale of -1 on x at a tick, as sprites do, and tells where its child then is
public class Flipper2D : SimulatedIdentity
{
    public Transform hand;
    public int when = 20, ticks;
    public Vector3 handAt, handRight;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when)
        {
            Vector3 scale = transform.localScale;
            scale.x *= -1;
            transform.localScale = scale;
        }
        handAt = hand.position;
        handRight = hand.TransformDirection(Vector3.right);
    }
}
