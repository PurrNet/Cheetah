// A crate that rests and sleeps, and that the test pushes along the floor: its Stays come again as it wakes, with no
// Enter, as Unity's do.

using PurrNet.Cheetah;
using UnityEngine;

public class Nudged : SimulatedIdentity
{
    public int enters, stays;

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision) => enters += 1;

    [On<Events.Touched2D>]
    void OnCollisionStay2D(Collision2D collision) => stays += 1;
}
