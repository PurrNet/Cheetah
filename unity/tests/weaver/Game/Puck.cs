// A simulated class whose code reaches its object's body, the package's PurrRigidbody: its facts need Box3D.Body, and
// the component Unity's editor is to add with it is the package's (IdentityWeaver.Stamp). The 2D body the same way:
// Box2D.Body in its facts, PurrRigidbody2D for it.

using PurrNet.Cheetah;
using UnityEngine;

namespace Fixture
{
    public class Puck : SimulatedIdentity
    {
        [Simulate]
        void Slide()
        {
            var rb = GetComponent<PurrRigidbody>();
            rb.AddForce(Vector3.forward);
        }

        [Simulate]
        void Skid()
        {
            var rb = GetComponent<PurrRigidbody2D>();
            rb.AddForce(Vector2.up);
        }
    }
}
