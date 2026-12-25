// An object with no collider: its GetComponent<Collider2D>() is none, and HasComponent says so. The Blinker's, asked
// through the object an overlap found, is there.

using PurrNet.Cheetah;
using UnityEngine;

public class Lookout : SimulatedIdentity
{
    public bool asked, ownIsNone, hasOwn, othersIsThere;

    [Simulate]
    void Look()
    {
        var found = Physics2D.OverlapPoint(new Vector2(10, 0));
        if (asked || found == null)
            return;
        asked = true;
        ownIsNone = GetComponent<Collider2D>() == null;
        hasOwn = HasComponent<Collider2D>();
        othersIsThere = found.gameObject.GetComponent<Collider2D>() != null;
    }
}
