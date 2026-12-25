using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Changes the colliders of other objects, as its twin UnityShutter does Unity's (Assets/Editor/SwitchesSetup.cs): on its
    // 5th tick it turns on two that are off in the Inspector, on its 60th it turns off the second collider of its wall
    // alone, and on its 100th it makes the wall's first a trigger.
    public class Shutter : SimulatedIdentity
    {
        public GameObject wall;
        public Collider second;
        public BoxCollider knob;
        public Collider slab;
        public int ticks;
        public int found;
        public bool shut;

        [Simulate]
        void Tick()
        {
            ticks += 1;
            if (ticks == 5)
            {
                knob.enabled = true;
                slab.enabled = true;
            }
            if (ticks == 60)
            {
                second.enabled = false;
                foreach (var each in wall.GetComponentsInChildren<Collider>())
                    if (each.enabled) found += 1;
            }
            if (ticks == 100)
                wall.GetComponent<Collider>().isTrigger = true;
            shut = second.enabled;
        }
    }
}
