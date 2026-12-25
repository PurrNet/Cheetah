// Another object's colliders from code, as Unity has them: turned off and on, made a trigger and asked, one at a time
// where the object has several. The Keeper's fields name colliders as the Inspector would: the second of a Wall's, one
// on a child object, and a list of both. On its third tick it turns off the Wall's second collider, by the field; on its
// tenth the Wall's first, by GetComponent, and makes the child's a trigger, by GetComponentInChildren; on its thirtieth
// it turns every one on and solid again, in a loop over what GetComponentsInChildren finds; on its sixtieth those of its
// list off, on its eightieth on; and from its hundredth it turns off whatever a ray down at x 3 meets.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Another object's colliders turned off, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct Crate : IComponent { public int over; }

public class Keeper : SimulatedIdentity
{
    public GameObject wall;
    public Collider second;
    public SphereCollider ball;
    public Collider none;
    public List<Collider> both;
    public int ticks;
    public int found;
    public bool secondOn, ballTrigger, rayWasSecond, hasCapsule, noneThere;

    [Simulate]
    void Keep()
    {
        ticks += 1;
        if (ticks == 3)
            second.enabled = false; // expect: PCS0938
        if (ticks == 10)
        {
            wall.GetComponent<Collider>().enabled = false; // expect: PCS0938
            wall.GetComponentInChildren<SphereCollider>().isTrigger = true; // expect: PCS0938
        }
        if (ticks == 30)
        {
            found = 0;
            foreach (var each in wall.GetComponentsInChildren<Collider>())
            {
                each.enabled = true;
                each.isTrigger = false;
                found += 1;
            }
        }
        if (ticks == 60 || ticks == 80)
            foreach (var each in both)
                each.enabled = ticks == 80; // expect: PCS0938
        if (ticks >= 100 && Physics.Raycast(new Vector3(3, 0.6f, 0), Vector3.down, out RaycastHit hit, 1f))
        {
            rayWasSecond = hit.collider == second;
            hit.collider.enabled = false;
        }
        secondOn = second.enabled;
        ballTrigger = ball.isTrigger; // expect: PCS0938
        hasCapsule = wall.TryGetComponent(out CapsuleCollider _);
        noneThere = none != null;
    }
}
