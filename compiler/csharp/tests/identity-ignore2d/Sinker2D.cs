// At rest on the floor; on its tenth tick it says its pair with the floor never touches, and on its thirteenth that it
// does again (IgnoreCollision's third argument, named), by a method of its own that a [Simulate] method calls: it sinks
// into the floor for three ticks and is pushed back out onto it. Saying the pair of a collider with itself, or with
// none, changes nothing.

using PurrNet.Cheetah;
using UnityEngine;

public class Sinker2D : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Sink()
    {
        ticks += 1;
        if (ticks == 10)
            Pair(true);
        if (ticks == 13)
            Pair(false);
        if (ticks == 20)
        {
            var mine = GetComponent<Collider2D>();
            Physics2D.IgnoreCollision(mine, mine);
            Physics2D.IgnoreCollision(mine, Physics2D.OverlapPoint(new Vector2(0, 50)));
        }
    }

    void Pair(bool ignore)
    {
        var floor = Physics2D.OverlapPoint(new Vector2(15, -0.5f));
        Physics2D.IgnoreCollision(GetComponent<Collider2D>(), floor, ignore: ignore);
    }
}
