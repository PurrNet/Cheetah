using UnityEngine;

namespace Yard2D
{
    // Hearer2D's twin on the Hits2D scene's objects that UnityOnlyPhysics keeps Unity's (Assets/Editor/HitsSetup2D.cs):
    // what Unity's 2D physics sends each object's scripts, which the tests hold the simulation's Hearer2D to. Plain C#,
    // which Unity runs: no simulated class. It logs each collision it hears, with the step and the colliders, so a count
    // that differs from the simulation's says why.
    public class UnityHearer2D : MonoBehaviour
    {
        public int triggerEnters, triggerExits, collisionEnters, collisionExits;

        void OnTriggerEnter2D(Collider2D other) => triggerEnters += 1;

        void OnTriggerExit2D(Collider2D other) => triggerExits += 1;

        void OnCollisionEnter2D(Collision2D collision)
        {
            collisionEnters += 1;
            Said("OnCollisionEnter2D", collision);
        }

        void OnCollisionExit2D(Collision2D collision)
        {
            collisionExits += 1;
            Said("OnCollisionExit2D", collision);
        }

        void Said(string what, Collision2D collision)
        {
            Debug.Log($"[measured] {name}.{what} at step {Mathf.RoundToInt(Time.fixedTime / Time.fixedDeltaTime)}: its {collision.otherCollider.name} " +
                      $"and {collision.collider.name}, {collision.contactCount} contacts, relative speed {collision.relativeVelocity.magnitude:0.00}, " +
                      $"y {transform.position.y:0.000}");
        }
    }
}
