// A ball that sticks to what it falls on, as a Unity tutorial's sticky ball does: touching a body, it gives itself a
// FixedJoint to it, set in the lines right after AddComponent (which the joint is made with, at the end of the tick).
// 20 ticks after, it lets go: Destroy of its GetComponent<PurrFixedJoint>().

using PurrNet.Cheetah;
using UnityEngine;

public class Sticky : SimulatedIdentity
{
    public int stuck, held, let;
    public bool joined;

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision)
    {
        if (joined || collision.gameObject.GetComponent<PurrRigidbody>() == null)
            return;
        var joint = gameObject.AddComponent<PurrFixedJoint>();
        joint.connectedBody = collision.gameObject.GetComponent<PurrRigidbody>();
        joint.breakForce = 1000;
        joined = true;
        stuck += 1;
    }

    [Simulate]
    void FixedUpdate()
    {
        var joint = GetComponent<PurrFixedJoint>();
        if (joint == null)
            return;
        held += 1;
        if (held == 20)
        {
            Destroy(joint);
            let += 1;
        }
    }
}
