using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// A local place written right after a SetParent that keeps the place in the world (PCS0589): the parent is given when
// the tick ends, where what was written would be worked out again from the world's
public class Pod : SimulatedIdentity
{
    public Pod rig;
    public Vector3 seat;
    public bool seated;

    [Command]
    public void Dock([Sender] PlayerID sender = default)
    {
        transform.SetParent(rig.transform); // expect: PCS0589
        transform.localPosition = seat;
        transform.localRotation = Quaternion.identity;
    }

    [Command]
    public void Take([Sender] PlayerID sender = default)
    {
        if (rig == null)
            return;
        rig.transform.SetParent(transform, true); // expect: PCS0589
        if (seated)
            rig.transform.localPosition = seat;
    }

    [Command]
    public void Sit([Sender] PlayerID sender = default)
    {
        transform.parent = rig.transform; // expect: PCS0589
        transform.SetLocalPositionAndRotation(seat, Quaternion.identity);
    }

    // ---- As meant: none of these is said ----

    [Command]
    public void DockHere([Sender] PlayerID sender = default)
    {
        transform.SetParent(rig.transform, false);
        transform.localPosition = seat;
    }

    // Its place in the world, which SetParent keeps
    [Command]
    public void Drop([Sender] PlayerID sender = default)
    {
        transform.SetParent(null);
        transform.position = seat;
    }

    // Another's local place, and its own read
    [Command]
    public void Push([Sender] PlayerID sender = default)
    {
        if (rig == null)
            return;
        transform.SetParent(null);
        rig.transform.localPosition = transform.localPosition;
    }

    // Given once, and placed every tick after
    [Simulate]
    void Ride()
    {
        if (transform.parent == null) // expect: PCS0908
            transform.SetParent(rig.transform);
        transform.localPosition = seat;
    }
}
