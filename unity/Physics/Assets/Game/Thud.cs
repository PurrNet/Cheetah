using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // A crate of the Touches scene (Assets/Editor/TouchesSetup.cs) whose [On, Local] hears its touches as plain C#, which
    // Unity's runner calls as this machine hears the physics' event: what it landed on is
    // Unity's own GameObject, and the collider it landed on and its own are Unity's own Colliders, null where the object
    // has more than one the touch could be. What it keeps is this machine's ([Local]), and the first touch alone.
    public class Thud : SimulatedIdentity
    {
        [Local] public int thuds;
        [Local] public GameObject shownOn;
        [Local] public Collider shownCollider, ownCollider;

        [On<Events.Touched>, Local]
        void OnTouchedLocal(Events.Touched t)
        {
            thuds += 1;
            if (thuds > 1)
                return;
            shownOn = t.other;
            shownCollider = t.collider;
            ownCollider = t.thisCollider;
        }
    }
}
