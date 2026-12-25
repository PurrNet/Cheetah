using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // The root of the Stall prefab, which Unity saved with the tag "Respawn", and of the Cart prefab, saved with
    // none (Assets/Editor/MarketSetup.cs). A Market makes both (Market.cs). What an object was tagged in the
    // Inspector is what the simulation's code asks of its entity: the tag is no text there, and `CompareTag` is
    // whether the entity has what the build gave every object saved with that tag.
    public class Stall : SimulatedIdentity
    {
        public int number;      // Which the market made it as; a scene's own is 0
        public int stock;       // What its prefab holds, or its scene's own value over it
        public int ticks;
        public bool open;       // Whether it has the tag its prefab was saved with...
        public bool closed;     // ...and the one the simulation gives the second stall made, on its twentieth tick

        [Simulate]
        void Trade()
        {
            ticks += 1;
            open = CompareTag("Respawn");
            closed = tag == "Finish";
            if (number == 2 && ticks == 20) tag = "Finish";
        }
    }
}
