// A second class on the zone's entity that hears its Stay too: each class's method runs once a pair a tick, as two
// scripts on one object each hear Unity's once. In a namespace of its own, as a Unity project's scripts often are:
// its keepers name it from outside it.

using PurrNet.Cheetah;
using UnityEngine;

namespace Chimes
{
    public class Hum : SimulatedIdentity
    {
        public int stays;

        [On<Events.Touched>]
        void OnTriggerStay(Collider other) => stays += 1;
    }
}
