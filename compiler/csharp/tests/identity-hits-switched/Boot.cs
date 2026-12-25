// A box under a falling body whose own class makes it a trigger and solid again: solid, it falls through a Zone's trigger
// and lands on the floor and hears neither, as Unity's PhysX tells a solid child collider's object of nothing. On its
// 100th tick it is a trigger, sinks into the floor and hears it come in once; on its 150th it is solid again, and hears
// the floor leave, once, though it is no trigger by then.

using PurrNet.Cheetah;
using UnityEngine;

public class Boot : SimulatedIdentity
{
    public int ticks, triggers, exits, collisions;

    [Simulate]
    void Change()
    {
        ticks += 1;
        if (ticks == 100)
            GetComponent<Collider>().isTrigger = true;
        if (ticks == 150)
            GetComponent<Collider>().isTrigger = false;
    }

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other) => triggers += 1;

    [On<Events.Parted>]
    void OnTriggerExit(Collider other) => exits += 1;

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision) => collisions += 1;
}
