using System.Collections.Generic;
using UnityEngine;

namespace Yard
{
    // Updraft's lift as Unity's own physics gives it: the same code, plain C#, which Unity runs on a trigger that
    // UnityOnlyPhysics keeps Unity's, whose OnTriggerEnter and OnTriggerExit Unity sends after its own step, which
    // comes after every FixedUpdate. The push is of a Rigidbody of Unity's own, which nothing of the package touches.
    // `enteredY` is where the body was as it was said to have come in.
    public class UnityUpdraft : MonoBehaviour
    {
        public float lift = 6f;
        public int steps, held, enteredAt, leftAt;
        public float enteredY;
        readonly List<Rigidbody> inside = new List<Rigidbody>();

        void OnTriggerEnter(Collider other)
        {
            Rigidbody rb = other.attachedRigidbody;
            if (rb != null && !inside.Contains(rb))
            {
                inside.Add(rb);
                enteredAt = steps;
                enteredY = rb.position.y;
            }
        }

        void OnTriggerExit(Collider other)
        {
            Rigidbody rb = other.attachedRigidbody;
            if (inside.Remove(rb))
                leftAt = steps;
        }

        void FixedUpdate()
        {
            steps += 1;
            foreach (Rigidbody rb in inside)
                rb.AddForce(Vector3.up * lift, ForceMode.Acceleration);
            held += inside.Count;
        }
    }
}
