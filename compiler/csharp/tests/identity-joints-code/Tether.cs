// A box hinged to the first post at its first tick, which keeps the second post's body; at tick 10 the second post is
// destroyed, and at tick 12 the hinge is connected to its body, which is the world, as Unity has a destroyed body; at
// tick 15 it's connected to the first post again.

using PurrNet.Cheetah;
using UnityEngine;

public class Tether : SimulatedIdentity
{
    public int ticks;
    public bool connected, toWorld, again;
    PurrHingeJoint hinge;
    PurrRigidbody kept;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (ticks == 1)
        {
            kept = First(true);
            hinge = gameObject.AddComponent<PurrHingeJoint>();
            hinge.connectedBody = First(false);
            hinge.anchor = new Vector3(0, 1, 0);
            return;
        }
        if (hinge == null)
            return;
        if (ticks == 2)
            connected = hinge.connectedBody != null;
        if (ticks == 12)
            hinge.connectedBody = kept;
        if (ticks == 13)
            toWorld = hinge.connectedBody == null;
        if (ticks == 15)
            hinge.connectedBody = First(false);
        if (ticks == 16)
            again = hinge.connectedBody != null;
    }

    PurrRigidbody First(bool second)
    {
        foreach (var post in FindObjectsByType<Post>(FindObjectsSortMode.None))
            if (post.second == second)
                return post.GetComponent<PurrRigidbody>();
        return default;
    }
}
