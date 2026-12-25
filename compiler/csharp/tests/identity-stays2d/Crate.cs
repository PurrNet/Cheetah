// A crate dropped onto the floor. OnCollisionEnter runs as it lands, OnCollisionStay every tick after while it is
// awake, with what Unity hands it (the floor through `gameObject`, the points, how fast the floor comes at it), and
// OnCollisionExit as it leaves the floor; never a Stay on the tick of its Enter or its Exit.

using PurrNet.Cheetah;
using UnityEngine;

public class Crate : SimulatedIdentity
{
    public int enters, stays, exits, points;
    public bool onFloor;
    public float came, lowest;

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision) => enters += 1;

    [On<Events.Touched2D>]
    void OnCollisionStay2D(Collision2D collision)
    {
        stays += 1;
        onFloor = collision.gameObject.GetComponent<Floor>() != null;
        points = collision.contactCount;
        came = collision.relativeVelocity.magnitude;
        lowest = 100;
        foreach (ContactPoint2D contact in collision.contacts)
            lowest = Mathf.Min(lowest, contact.point.y);
    }

    [On<Events.Parted2D>]
    void OnCollisionExit2D(Collision2D collision) => exits += 1;
}
