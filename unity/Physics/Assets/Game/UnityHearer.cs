using UnityEngine;

namespace Yard
{
    // Hearer's twin on the Hits scene's objects that UnityOnlyPhysics keeps Unity's (Assets/Editor/HitsSetup.cs): what
    // PhysX sends each object's scripts, which the tests hold the simulation's Hearer to. Plain C#, which Unity runs: no
    // simulated class. It logs each collision it hears, with the step and the colliders, so a count that differs from
    // the simulation's says why.
    public class UnityHearer : MonoBehaviour
    {
        public int triggerEnters, triggerExits, collisionEnters, collisionExits;

        void OnTriggerEnter(Collider other) => triggerEnters += 1;

        void OnTriggerExit(Collider other) => triggerExits += 1;

        void OnCollisionEnter(Collision collision)
        {
            collisionEnters += 1;
            Said("OnCollisionEnter", collision);
        }

        void OnCollisionExit(Collision collision)
        {
            collisionExits += 1;
            Said("OnCollisionExit", collision);
        }

        void Said(string what, Collision collision)
        {
            var mine = collision.contactCount > 0 ? collision.GetContact(0).thisCollider.name : "(no contact)";
            Debug.Log($"[measured] {name}.{what} at step {Mathf.RoundToInt(Time.fixedTime / Time.fixedDeltaTime)}: its {mine} " +
                      $"and {collision.collider.name}, {collision.contactCount} contacts, relative speed {collision.relativeVelocity.magnitude:0.00}, " +
                      $"y {transform.position.y:0.000}, up {transform.up.y:0.000}");
        }
    }
}
