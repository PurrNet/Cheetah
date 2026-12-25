// Another object's 2D colliders from code, as Unity has them: turned off, made a trigger, moved, given a material and
// asked, one at a time where the object has several, a polygon of two convex pieces as one. The Keeper's fields name
// colliders as the Inspector would, by their kinds. On its third tick it turns off the Wall's polygon, its second
// collider; on its tenth its box, the first, by GetComponent, and on its thirtieth both on again, in a loop over what
// GetComponentsInChildren finds. On its fortieth the circle of a child object is moved up by its offset and given a
// material. From its fiftieth it holds the Ledge's effector turned over, whose crate falls through both of its boxes.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Another object's 2D colliders turned off, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct Crate : IComponent { public int over; }

public class Keeper2D : SimulatedIdentity
{
    public GameObject wall;
    public PolygonCollider2D poly;
    public CircleCollider2D ball;
    public PlatformEffector2D ledge;
    public PhysicsMaterial2D ice;
    public int ticks;
    public int found;
    public float turned;
    public Vector2 place;
    public bool polyOn, boxTrigger, isPoly, noEdge;

    [Simulate]
    void Keep()
    {
        ticks += 1;
        if (ticks == 3)
            poly.enabled = false; // expect: PCS0938
        if (ticks == 10)
            wall.GetComponent<BoxCollider2D>().isTrigger = true; // expect: PCS0938
        if (ticks == 30)
        {
            found = 0;
            foreach (var each in wall.GetComponentsInChildren<Collider2D>())
            {
                each.enabled = true;
                each.isTrigger = false;
                found += 1;
            }
        }
        if (ticks == 40)
        {
            ball.offset = ball.offset + new Vector2(0, 0.5f); // expect: PCS0938
            ball.sharedMaterial = ice;
        }
        if (ticks == 50)
            ledge.rotationalOffset += 180; // expect: PCS0938
        polyOn = poly.enabled;
        boxTrigger = wall.GetComponent<Collider2D>().isTrigger; // expect: PCS0938
        isPoly = wall.GetComponentInChildren<PolygonCollider2D>() == poly;
        noEdge = wall.GetComponent<EdgeCollider2D>() == null;
        place = ball.offset;
        turned = ledge.rotationalOffset;
    }
}
