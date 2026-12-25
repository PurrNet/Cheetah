using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// A body put somewhere by a [Command] or an [On<T>], which run where the tick's step is done, and snapped there: its
// Transform, which is what is shown, goes with it, and the jump is seen in the tick of its snap
public class Rig : SimulatedIdentity
{
    public Rig other;
    public Vector3 home;
    PurrRigidbody rb;

    void Awake()
    {
        rb = GetComponent<PurrRigidbody>();
    }

    [Command]
    public void Teleport(Vector3 to, float yaw, [Sender] PlayerID sender = default)
    {
        rb.linearVelocity = Vector3.zero;
        rb.position = to;
        rb.rotation = Quaternion.Euler(0f, yaw, 0f);
        entity.Snap();
    }

    // In a method it calls, and as a statement with no block of its own
    [On<Moved>]
    void Hear(Moved moved)
    {
        if (moved.home)
            rb.position = home;
        else
            Shift(moved.by);
        entity.Snap();
    }

    void Shift(Vector3 by) => rb.position += by;

    // Snapped by a method it calls, which is this one's to answer for
    [Command]
    public void Return([Sender] PlayerID sender = default)
    {
        rb.rotation = Quaternion.identity;
        Reset();
    }

    void Reset()
    {
        rb.position = home;
        entity.Snap();
    }

    // Another's, through a reference
    [On<Moved>]
    void Bring(Moved moved)
    {
        if (other == null)
            return;
        var body = other.GetComponent<PurrRigidbody>();
        body.position = home; // expect: PCS0938
        body.linearVelocity = Vector3.zero;
        other.entity.Snap();
    }

    // Snapped nowhere: the body alone, as Unity's own is until its next step
    [On<Moved>]
    void Nudge(Moved moved)
    {
        rb.position += moved.by;
    }

    // Before the step, which moves the Transform in this same tick
    [Simulate]
    void Wrap()
    {
        if (rb.position.x < 100f)
            return;
        rb.position = home;
        entity.Snap();
        Send(new Moved { home = true });
    }
}
