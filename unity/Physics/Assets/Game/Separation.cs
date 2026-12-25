using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // The corpus's separation (RTS/Separation.cs) in simulated code: an overlap into an array the class keeps for it,
    // `static readonly Collider[] buffer = new Collider[32]`, read to the count the call returns.
    // It runs in FixedUpdate where the corpus's runs in Update, so that its twin
    // UnitySeparation, Unity's own, runs once a step as it does; it pushes from its second tick to its 60th, so what it
    // did stays to be read. Beside the corpus's lines: how many the overlap found on the second tick, and how many an
    // array one long kept of the same overlap. Its object is a collider with no PurrRigidbody, which it moves by its Transform,
    // as the corpus's units are: its static body goes with it (Box3D's StaticAtTransform, in Unity).
    public class Separation : SimulatedIdentity
    {
        public float radius = 1.2f;
        public float strength = 4f;
        public float maxPush = 3f;
        public LayerMask unitLayer;
        public int pushes = 60;
        public int ticks;
        public int found = -1;
        public int keptInOne = -1;

        private static readonly Collider[] buffer = new Collider[32];
        private static readonly Collider[] one = new Collider[1];

        [Simulate]
        void FixedUpdate()
        {
            ticks += 1;
            // From the second tick: in the simulation a query in the first tick finds nothing, the scene's bodies being in
            // Box3D's world from its first step (unity/dev.purrnet.cheetah/Documentation~/physics.md, "Where it behaves differently from Unity")
            if (ticks < 2 || ticks > pushes) return;
            int count = Physics.OverlapSphereNonAlloc(transform.position, radius, buffer, unitLayer);
            if (ticks == 2)
            {
                found = count;
                keptInOne = Physics.OverlapSphereNonAlloc(transform.position, radius, one, unitLayer);
            }
            Vector3 push = Vector3.zero;

            for (int i = 0; i < count; i++)
            {
                Collider c = buffer[i];
                if (c.gameObject == gameObject) continue;

                Vector3 away = transform.position - c.transform.position;
                away.y = 0f;
                float dist = away.magnitude;
                if (dist < 0.0001f)
                {
                    // exactly on top of each other, pick any direction
                    away = new Vector3(Random.value - 0.5f, 0f, Random.value - 0.5f);
                    dist = away.magnitude;
                }

                float weight = 1f - Mathf.Clamp01(dist / radius);
                push += away / dist * weight;
            }

            if (push != Vector3.zero)
            {
                push = Vector3.ClampMagnitude(push * strength, maxPush);
                transform.position += push * Match.deltaTime;
            }
        }
    }
}
