// A crate dropped onto the floor. Its OnCollisionEnter runs as it lands: how fast the floor came at it as the tick
// began (`relativeVelocity`, up), where the two touch and the way the floor pushes it (up, from the floor towards the
// crate), all its points' push (`impulse`), and what it landed on, reached as Unity's is: the floor's Floor, changed
// through the reference. It runs again as a pebble lands on its top, with the pebble's one point alone, pushing it
// down, and none of the floor's. Its OnCollisionExit never runs: nothing leaves it.

using PurrNet.Cheetah;
using UnityEngine;

public class Crate : SimulatedIdentity
{
    public int landings, parted, points, struck;
    public float speed, lowest, push;
    public Vector3 came, normal, strikeNormal;
    public bool onFloor, ownCollider;

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision)
    {
        landings += 1;
        var floor = collision.gameObject.GetComponent<Floor>();
        if (floor == null)
        {
            struck = collision.contactCount;
            if (struck > 0)
                strikeNormal = collision.GetContact(0).normal;
            return;
        }
        onFloor = true;
        floor.landed += 1;
        came = collision.relativeVelocity;
        speed = collision.relativeVelocity.magnitude;
        points = collision.contactCount;
        if (points > 0)
        {
            normal = collision.GetContact(0).normal;
            ownCollider = collision.thisCollider == collision.contacts[0].thisCollider;
        }
        lowest = 100;
        foreach (ContactPoint contact in collision.contacts)
            lowest = Mathf.Min(lowest, contact.point.y);
        push = collision.impulse.magnitude;
    }

    [On<Events.Parted>]
    void OnCollisionExit(Collision collision) => parted += 1;
}
