// An object that puts itself on another layer from code, as a Unity script does when something dies or turns to a
// ghost: `gameObject.layer = ...` moves the object, and its collider with it, to the layer, which a query's mask then
// finds it by. On its third tick it goes to Ghost (8, the first after Unity's own in a folder's C#); a layer out of
// Unity's 0 to 31 changes nothing, as Unity's refuses one. What it reads of its own layer each tick is kept.

using PurrNet.Cheetah;
using UnityEngine;

public class Shifter : SimulatedIdentity
{
    public int ticks, mine;

    [Simulate]
    void Shift()
    {
        ticks += 1;
        mine = gameObject.layer;
        if (ticks == 3)
            gameObject.layer = LayerMask.NameToLayer("Ghost");
        if (ticks == 5)
            gameObject.layer = 40;
    }
}
