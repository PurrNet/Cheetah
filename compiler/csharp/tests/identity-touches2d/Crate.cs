// A crate dropped onto the floor. Its OnCollisionEnter2D runs as it lands: how fast the floor came at it as the tick
// began (`relativeVelocity`, up), where the two touch and the way the floor pushes it (up, from the floor towards the
// crate), its points' push (`normalImpulse`), where the floor is (`collision.transform`, read of its body: it has no
// Transform), and what it landed on, reached as Unity's is: the floor's Floor, changed through the reference. Unity 2D
// names this object's collider `otherCollider`, the floor's `collider`. It runs again as a pebble lands on its top,
// with the pebble's one point alone, pushing it down, and none of the floor's. Its OnCollisionExit2D never runs:
// nothing leaves it.

using PurrNet.Cheetah;
using UnityEngine;

public class Crate : SimulatedIdentity
{
    public int landings, parted, points, struck;
    public float speed, lowest, push;
    public Vector2 came, normal, strikeNormal, floorAt;
    public bool onFloor, ownCollider, floorCollider, touchOn;

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision)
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
        floorAt = collision.transform.position;
        came = collision.relativeVelocity;
        speed = collision.relativeVelocity.magnitude;
        points = collision.contactCount;
        if (points > 0)
        {
            normal = collision.GetContact(0).normal;
            ownCollider = collision.otherCollider == collision.contacts[0].otherCollider;
            floorCollider = collision.collider == collision.contacts[0].collider && collision.collider.GetComponent<Floor>() != null;
        }
        lowest = 100;
        foreach (ContactPoint2D contact in collision.contacts)
        {
            lowest = Mathf.Min(lowest, contact.point.y);
            push += contact.normalImpulse;
        }
        touchOn = collision.enabled;
    }

    [On<Events.Parted2D>]
    void OnCollisionExit2D(Collision2D collision) => parted += 1;
}
