// The overlaps and the checks, from (5, 1, 0), in the ledge: of every layer by Unity's default for an overlap, of the
// ledge's layer alone, in the trigger with and without triggers, a capsule through the wall, and one lying along x
// over the floor. A Collider an overlap gives is the entity whose collider it is, as a hit's is.

using PurrNet.Cheetah;
using UnityEngine;

public class Counter : SimulatedIdentity
{
    public int near, nearGround, targets, inTrigger, inTriggerSolid, through;
    public bool crowded, crowdedSolid, boxed, pill, lying;

    [Simulate]
    void Count()
    {
        near = Physics.OverlapSphere(transform.position, 1.5f).Length; // 2: the ledge, and the floor under it
        Collider[] ground = Physics.OverlapSphere(transform.position, 1.5f, 1 << 8);
        nearGround = ground.Length; // 1: the ledge
        targets = 0;
        foreach (var each in ground)
            if (each.GetComponent<Target>() != null)
                targets += 1;
        var trigger = new Vector3(-5, 2, 0);
        inTrigger = Physics.OverlapBox(trigger, Vector3.one * 0.1f).Length; // 1
        inTriggerSolid = Physics.OverlapBox(trigger, Vector3.one * 0.1f, Quaternion.identity, -1, QueryTriggerInteraction.Ignore).Length; // 0
        crowded = Physics.CheckSphere(trigger, 0.1f);
        crowdedSolid = Physics.CheckSphere(trigger, 0.1f, -1, QueryTriggerInteraction.Ignore);
        boxed = Physics.CheckBox(trigger, Vector3.one * 0.1f, Quaternion.identity, -1, QueryTriggerInteraction.Collide);
        pill = Physics.CheckCapsule(new Vector3(0, 0, 5), new Vector3(0, 2, 5), 0.25f); // its lower end in the floor
        through = Physics.OverlapCapsule(new Vector3(0, 3, 9), new Vector3(0, 3, 11), 0.25f).Length; // 1: the wall
        // false: it lies along x, a quarter of a meter over the floor (stood on end about its middle, it would reach it)
        lying = Physics.CheckCapsule(new Vector3(10, 1, 0), new Vector3(12, 1, 0), 0.25f);
    }
}
