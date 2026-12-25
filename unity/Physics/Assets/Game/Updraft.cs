using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // A trigger that lifts what's in it, in simulated code: each body that comes in is kept in a List<PurrRigidbody>
    // (`other.GetComponent<PurrRigidbody>()`, once), each that leaves is taken out, and each tick every body in the list is lifted
    // 6 m/s² (ForceMode.Acceleration), half the project's gravity, so a crate dropped through it falls slower while
    // inside. The tick it came in and the tick it left, and how
    // many ticks it was held, are kept for plain C# to read; beside it UnityUpdraft does the same for a twin that
    // UnityOnlyPhysics keeps Unity's own.
    public class Updraft : SimulatedIdentity
    {
        public float lift = 6f;
        public int ticks, held, enteredAt, leftAt;
        List<PurrRigidbody> inside = new List<PurrRigidbody>();

        [On<Events.Touched>]
        void OnTriggerEnter(Collider other)
        {
            PurrRigidbody rb = other.GetComponent<PurrRigidbody>();
            if (rb != null && !inside.Contains(rb))
            {
                inside.Add(rb);
                enteredAt = ticks;
            }
        }

        [On<Events.Parted>]
        void OnTriggerExit(Collider other)
        {
            PurrRigidbody rb = other.GetComponent<PurrRigidbody>();
            if (inside.Remove(rb))
                leftAt = ticks;
        }

        [Simulate]
        void FixedUpdate()
        {
            ticks += 1;
            foreach (PurrRigidbody rb in inside)
                rb.AddForce(Vector3.up * lift, ForceMode.Acceleration);
            held += inside.Count;
        }
    }
}
