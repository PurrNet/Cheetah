using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A crate on a platform of its own that drops through it: on
    // its `offAt`th tick its own code turns its Collider2D off, and it falls through the platform, meeting nothing; on
    // its `onAt`th it turns it on again, and lands on the floor under the platform. Whether `enabled` read it on as each
    // tick began is kept, for plain C# to read. Its twin that UnityOnlyPhysics keeps Unity's does the same in plain C#
    // (Dropping2D).
    public class Dropper2D : SimulatedIdentity
    {
        public int offAt = 20, onAt = 60;
        public int ticks;
        public bool on;

        [Simulate]
        void Drop()
        {
            on = GetComponent<Collider2D>().enabled;
            ticks += 1;
            if (ticks == offAt)
                GetComponent<Collider2D>().enabled = false;
            if (ticks == onAt)
                GetComponent<Collider2D>().enabled = true;
        }
    }
}
