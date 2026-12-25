// At rest on the floor until its tenth tick, when it finds the floor (Physics2D.OverlapPoint, at a point of the floor's
// far from it) and says their pair never touches: it parts from the floor in that tick's step, and hears it part
// (OnCollisionExit2D, as Unity sends for a touching pair it is told to ignore), and falls through it as through nothing.
// What it reads of the pair each tick, after its own call, is kept: false to the ninth tick and true from the tenth,
// either way round.

using PurrNet.Cheetah;
using UnityEngine;

public class Faller2D : SimulatedIdentity
{
    public int ticks;
    public bool ignoring;
    public int exits;

    [Simulate]
    void Fall()
    {
        ticks += 1;
        var floor = Physics2D.OverlapPoint(new Vector2(15, -0.5f));
        var mine = GetComponent<Collider2D>();
        if (ticks == 10 && floor != null)
            Physics2D.IgnoreCollision(mine, floor);
        ignoring = floor != null && Physics2D.GetIgnoreCollision(floor, mine);
    }

    [On<Events.Parted2D>]
    void OnCollisionExit2D(Collision2D collision) => exits += 1;
}
