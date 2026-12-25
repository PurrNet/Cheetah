// A crate dropped onto the floor, which hears its touches as Unity's words have them. As it lands: what it landed on
// (`t.other`, a GameObject: its tag, its class, kept in a field and compared), whether that has a body of
// its own (`t.collider.GetComponentInParent<PurrRigidbody>()`: the floor is scenery), how fast the floor came at it as the tick began
// (`t.relativeVelocity`, up), where the two touch and the way the floor pushes it (`t.contacts`, up), and that the
// points are of its own collider (`t.thisCollider`). As a pebble lands on its top: the pebble's one point alone, pushing it
// down, and that it is not what the crate landed on. It never parts: nothing leaves it.

using PurrNet.Cheetah;
using UnityEngine;

public class Crate : SimulatedIdentity
{
    public int touches, parted, points, struck;
    public float speed, lowest;
    public Vector3 came, normal, strikeNormal;
    public bool onGround, scenery, ownCollider, struckByAnother;
    public GameObject landedOn;

    [On<Events.Touched>]
    void OnTouched(Events.Touched t)
    {
        if (t.trigger) return;                          // a trigger's touch and a solid one are one event
        touches += 1;
        var floor = t.other.GetComponent<Floor>();
        if (floor == null)
        {
            struck = t.contacts.Length;
            if (struck > 0)
                strikeNormal = t.contacts[0].normal;
            struckByAnother = t.other != landedOn;
            return;
        }
        onGround = t.other.CompareTag("Ground");
        floor.landed += 1;
        landedOn = t.other;
        scenery = t.collider.GetComponentInParent<PurrRigidbody>() == null;
        came = t.relativeVelocity;
        speed = t.relativeVelocity.magnitude;
        points = t.contacts.Length;
        if (points > 0)
        {
            normal = t.contacts[0].normal;
            ownCollider = t.thisCollider == t.contacts[0].thisCollider;
        }
        lowest = 100;
        foreach (ContactPoint contact in t.contacts)
            lowest = Mathf.Min(lowest, contact.point.y);
    }

    [On<Events.Parted>]
    void OnParted(Events.Parted p)
    {
        if (!p.trigger)
            parted += 1;
    }
}
