using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // The limb of a doll (Assets/Editor/MadeSetup.cs), on a hinge to the body of the doll's root
    public class Limb : SimulatedIdentity
    {
        public int ticks;
        public int held; // In how many of them its code had its hinge, connected to the body above it

        [Simulate]
        void Look()
        {
            ticks += 1;
            var hinge = GetComponent<PurrHingeJoint>();
            if (hinge != null && hinge.connectedBody == transform.parent.GetComponent<PurrRigidbody>()) held += 1;
        }
    }
}
