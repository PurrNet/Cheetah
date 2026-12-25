// A trapdoor that keeps its own collider in a field, as a Unity script does, and makes it a trigger from code: what
// rests on it falls through, and it hears that come in and go out. On its third tick it's made a trigger; on its
// fiftieth solid again (`this.door`, the same field), with the crate under it by then; on its fifty-fifth turned off,
// and on its sixtieth on again through GetComponent, which is the same collider. What it reads of the field's
// `enabled` and `isTrigger` each tick, before it sets them, is kept.

using PurrNet.Cheetah;
using UnityEngine;

public class Trapdoor : SimulatedIdentity
{
    public int ticks;
    public int entered;
    public int left;
    public bool on;
    public bool trigger;
    Collider door;

    void Awake()
    {
        door = GetComponent<Collider>();
    }

    [Simulate]
    void Swing()
    {
        ticks += 1;
        on = door.enabled;
        trigger = door.isTrigger;
        if (ticks == 3)
            door.isTrigger = true;
        else if (ticks == 50)
            this.door.isTrigger = false;
        else if (ticks == 55)
            door.enabled = false;
        else if (ticks == 60)
            GetComponent<Collider>().enabled = true;
    }

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        entered += 1;
    }

    [On<Events.Parted>]
    void OnTriggerExit(Collider other)
    {
        left += 1;
    }
}
