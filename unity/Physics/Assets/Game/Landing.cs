using UnityEngine;

namespace Yard
{
    // Unity's own OnCollisionEnter, on the crate that UnityOnlyPhysics keeps Unity's: what PhysX hands it as the crate
    // lands on the floor's collider, which the tests hold the simulation's Collision to (which way relativeVelocity and
    // a contact's normal point). Plain C#, which Unity runs: no simulated class.
    public class Landing : MonoBehaviour
    {
        public int landings;
        public Vector3 relativeVelocity, normal;
        public int contacts;

        void OnCollisionEnter(Collision collision)
        {
            landings += 1;
            if (landings > 1)
                return;
            relativeVelocity = collision.relativeVelocity;
            contacts = collision.contactCount;
            if (contacts > 0)
                normal = collision.GetContact(0).normal;
        }
    }
}
