using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // The corpus's magnet (Racing/Magnet.cs) in simulated code: as it starts it keeps every PurrRigidbody of the scene whose
    // object has its tag (FindObjectsOfType<PurrRigidbody>(), a List<PurrRigidbody> the class keeps), and each tick it pulls each
    // one toward itself, the more the nearer, dropping one that's gone.
    // It pulls for its first 15 ticks and then lets go, so what it gave stays to be read; beside it UnityMagnet
    // does the same to twins that UnityOnlyPhysics keeps Unity's own, which the tests hold this one's crate to. How many
    // it keeps is counted, for plain C# to read.
    public class Magnet : SimulatedIdentity
    {
        public float strength = 50f;
        public float range = 10f;
        public bool repel = false;
        public string affectedTag = "Metal";
        public int pulls = 15;
        public int ticks;
        public int kept;
        public int keptAtFirst = -1;

        private readonly List<PurrRigidbody> bodies = new List<PurrRigidbody>();

        [On<Events.Spawned>]
        void OnSpawned(Events.Spawned e)
        {
#pragma warning disable CS0618 // Obsolete, and what is tested: Unity's older search, as a game written before has it
            foreach (PurrRigidbody rb in FindObjectsOfType<PurrRigidbody>())
#pragma warning restore CS0618
            {
                if (rb.CompareTag(affectedTag))
                    bodies.Add(rb);
            }
            kept = bodies.Count;
        }

        [Simulate]
        void FixedUpdate()
        {
            ticks += 1;
            if (ticks == 1)
                keptAtFirst = bodies.Count;
            if (ticks > pulls)
                return;
            for (int i = bodies.Count - 1; i >= 0; i--)
            {
                PurrRigidbody rb = bodies[i];
                if (rb == null)
                {
                    bodies.RemoveAt(i);
                    continue;
                }

                Vector3 offset = transform.position - rb.position;
                float sqrDist = offset.sqrMagnitude;
                if (sqrDist > range * range || sqrDist < 0.01f) continue;

                // inverse square falloff
                float magnitude = strength / sqrDist;
                Vector3 force = offset.normalized * magnitude;
                rb.AddForce(repel ? -force : force);
            }
        }
    }
}
