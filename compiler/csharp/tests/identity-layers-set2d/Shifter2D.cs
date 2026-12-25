// identity-layers-set's Shifter on a 2D object: on its third tick it goes to Ghost (8), and its collider with it, which
// had no filter (it was on Default) and is given one; on its sixth it comes back to Default, its filter changed in this
// tick's step; a layer out of Unity's 0 to 31 changes nothing. What it reads of its own layer each tick is kept. Its
// code uses nothing of Unity's 2D physics: in a folder the game's packages say which step it's before (Box2D's alone
// here).

using PurrNet.Cheetah;
using UnityEngine;

public class Shifter2D : SimulatedIdentity
{
    public int ticks, mine;

    [Simulate]
    void Shift()
    {
        ticks += 1;
        mine = gameObject.layer;
        if (ticks == 3)
            gameObject.layer = LayerMask.NameToLayer("Ghost");
        if (ticks == 6)
            gameObject.layer = 0;
        if (ticks == 8)
            gameObject.layer = -1;
    }
}
