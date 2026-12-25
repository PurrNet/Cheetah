// A kinematic body that goes through a trigger: OnTriggerEnter2D once, OnTriggerStay2D each tick it is in from the
// tick after, and none on the tick of its OnTriggerExit2D or after.

using PurrNet.Cheetah;
using UnityEngine;

public class Passer : SimulatedIdentity
{
    public int enters, stays, exits;

    [On<Events.Touched2D>]
    void OnTriggerEnter2D(Collider2D other) => enters += 1;

    [On<Events.Touched2D>]
    void OnTriggerStay2D(Collider2D other) => stays += 1;

    [On<Events.Parted2D>]
    void OnTriggerExit2D(Collider2D other) => exits += 1;
}
