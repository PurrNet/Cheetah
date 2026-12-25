using UnityEngine;

namespace Yard2D
{
    // Unity's own OnCollisionEnter2D, on the ball that UnityOnlyPhysics keeps Unity's: what Unity's 2D physics hands it
    // as the ball lands on the floor's collider, which the tests hold the simulation's Collision2D to (which way
    // relativeVelocity and a contact's normal point, and how many contacts). Plain C#, which Unity runs: no simulated
    // class.
    public class Landing2D : MonoBehaviour
    {
        public int landings, contacts;
        public Vector2 relativeVelocity, normal;

        void OnCollisionEnter2D(Collision2D collision)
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
