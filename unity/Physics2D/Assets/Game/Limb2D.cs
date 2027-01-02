using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // The limb of a doll (Assets/Editor/Bodies2DSetup.cs), on a hinge to the body of the doll's root
    public class Limb2D : SimulatedIdentity
    {
        public int ticks;
        public int held; // In how many of them its code had its hinge, connected to the body above it

        [Simulate]
        void Look()
        {
            ticks += 1;
            var hinge = GetComponent<PurrHingeJoint2D>();
            if (hinge != null && hinge.enabled && hinge.connectedBody == transform.parent.GetComponent<PurrRigidbody2D>()) held += 1;
        }
    }
}
