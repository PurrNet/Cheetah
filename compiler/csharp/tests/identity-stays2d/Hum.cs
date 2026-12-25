// A second class on the zone's entity that hears its Stay too: each class's method runs once a pair a tick, as two
// scripts on one object each hear Unity's once.

using PurrNet.Cheetah;
using UnityEngine;

public class Hum : SimulatedIdentity
{
    public int stays;

    [On<Events.Touched2D>]
    void OnTriggerStay2D(Collider2D other) => stays += 1;
}
