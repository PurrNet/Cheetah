using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // Changes the colliders of other objects, as its twin UnityShutter2D does Unity's (Assets/Editor/SwitchesSetup2D.cs): on
    // its 5th tick it turns on a tilemap's that is off in the Inspector, on its 60th it turns off the second collider of
    // its wall alone, a polygon of several pieces, and on its 100th it makes the wall's first a trigger, moves a child
    // object's down a meter and turns a platform of two colliders over.
    public class Shutter2D : SimulatedIdentity
    {
        public GameObject wall;
        public PolygonCollider2D second;
        public BoxCollider2D knob;
        public Collider2D tiles;
        public PlatformEffector2D ledge;
        public int ticks;
        public int found;
        public bool shut;

        [Simulate]
        void Tick()
        {
            ticks += 1;
            if (ticks == 5)
                tiles.enabled = true;
            if (ticks == 60)
            {
                second.enabled = false;
                foreach (var each in wall.GetComponentsInChildren<Collider2D>())
                    if (each.enabled) found += 1;
            }
            if (ticks == 100)
            {
                wall.GetComponent<BoxCollider2D>().isTrigger = true;
                knob.offset = knob.offset - new Vector2(0, 1);
                ledge.rotationalOffset += 180;
            }
            shut = second.enabled;
        }
    }
}
