// A collider kept in a field from the object's own GetComponent, in Awake, and turned off and on through it: from the
// tick an overlap first finds it, it is turned off; the tick after, the overlap finds nothing there, `enabled` reads
// false, and it is turned on again through a local; the tick after that, the overlap finds it again. What the overlap
// found is another's collider to the code, whose `enabled` it reads.

using PurrNet.Cheetah;
using UnityEngine;

public class Blinker : SimulatedIdentity
{
    public int ticks, step, firstFound;
    public bool readOn, foundWhileOff, readOff, foundAgain, readAgain, foundSaysOn;
    Collider2D own;

    void Awake()
    {
        own = GetComponent<Collider2D>();
    }

    [Simulate]
    void Look()
    {
        ticks += 1;
        var found = Physics2D.OverlapPoint(new Vector2(10, 0));
        if (step == 0)
        {
            if (found == null)
                return;
            firstFound = ticks;
            foundSaysOn = found.enabled;
            readOn = own.enabled;
            own.enabled = false;
            step = 1;
        }
        else if (step == 1)
        {
            foundWhileOff = found != null;
            readOff = own.enabled;
            var mine = GetComponent<Collider2D>();
            mine.enabled = true;
            step = 2;
        }
        else if (step == 2)
        {
            foundAgain = found != null;
            readAgain = own.enabled;
            step = 3;
        }
    }
}
