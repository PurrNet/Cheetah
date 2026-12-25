// An object that turns its own collider off and on from code, as a Unity script does for a door that opens or a
// platform that drops what's on it: `GetComponent<Collider>().enabled = false` and nothing meets the collider and no
// query finds it until it's on again. On its third tick it turns it off; on its fifth it goes to the Ghost layer while
// it's off, which leaves it off; on its sixtieth it turns it on, and it's on Ghost. What it reads of its collider's
// `enabled` each tick, before it sets it, is kept.

using PurrNet.Cheetah;
using UnityEngine;

public class Switcher : SimulatedIdentity
{
    public int ticks;
    public bool on;

    [Simulate]
    void Switch()
    {
        ticks += 1;
        on = GetComponent<Collider>().enabled;
        if (ticks == 3)
            GetComponent<Collider>().enabled = false;
        if (ticks == 5)
            gameObject.layer = LayerMask.NameToLayer("Ghost");
        if (ticks == 60)
            gameObject.GetComponent<Collider>().enabled = true;
    }
}
