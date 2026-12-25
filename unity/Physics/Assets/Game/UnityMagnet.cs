using System.Collections.Generic;
using UnityEngine;

namespace Yard
{
    // Magnet's pull as Unity's own physics gives it: the same code, plain C#, which Unity runs, given the tag of the twins
    // that UnityOnlyPhysics keeps Unity's (Iron), so that of every Rigidbody Unity's FindObjectsOfType finds it keeps those
    // alone. A Rigidbody is Unity's own, which nothing of the package touches.
    public class UnityMagnet : MonoBehaviour
    {
        public float strength = 50f;
        public float range = 10f;
        public string affectedTag = "Iron";
        public int pulls = 15;
        public int steps;
        public int kept;
        public int keptAtFirst = -1;

        readonly List<Rigidbody> bodies = new List<Rigidbody>();

        void Start()
        {
#pragma warning disable CS0618 // Obsolete, and the Magnet's line: Unity's older search, as a game written before has it
            foreach (Rigidbody rb in FindObjectsOfType<Rigidbody>())
#pragma warning restore CS0618
            {
                if (rb.CompareTag(affectedTag))
                    bodies.Add(rb);
            }
            kept = bodies.Count;
        }

        void FixedUpdate()
        {
            steps += 1;
            if (steps == 1)
                keptAtFirst = bodies.Count;
            if (steps > pulls)
                return;
            for (int i = bodies.Count - 1; i >= 0; i--)
            {
                Rigidbody rb = bodies[i];
                if (rb == null)
                {
                    bodies.RemoveAt(i);
                    continue;
                }
                Vector3 offset = transform.position - rb.position;
                float sqrDist = offset.sqrMagnitude;
                if (sqrDist > range * range || sqrDist < 0.01f) continue;
                rb.AddForce(offset.normalized * (strength / sqrDist));
            }
        }
    }
}
