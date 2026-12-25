using UnityEngine;

namespace Yard
{
    // Separation as Unity's own physics gives it: the same code, plain C#, which Unity runs on a unit and a post that
    // UnityOnlyPhysics keeps Unity's, its overlap PhysX's into the array the class keeps.
    public class UnitySeparation : MonoBehaviour
    {
        public float radius = 1.2f;
        public float strength = 4f;
        public float maxPush = 3f;
        public LayerMask unitLayer;
        public int pushes = 60;
        public int steps;
        public int found = -1;
        public int keptInOne = -1;

        static readonly Collider[] buffer = new Collider[32];
        static readonly Collider[] one = new Collider[1];

        void FixedUpdate()
        {
            steps += 1;
            // From the second tick: in the simulation a query in the first tick finds nothing, the scene's bodies being in
            // Box3D's world from its first step (unity/dev.purrnet.cheetah/Documentation~/physics.md, "Where it behaves differently from Unity")
            if (steps < 2 || steps > pushes) return;
            int count = Physics.OverlapSphereNonAlloc(transform.position, radius, buffer, unitLayer);
            if (steps == 2)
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
                    away = new Vector3(Random.value - 0.5f, 0f, Random.value - 0.5f);
                    dist = away.magnitude;
                }
                float weight = 1f - Mathf.Clamp01(dist / radius);
                push += away / dist * weight;
            }
            if (push != Vector3.zero)
            {
                push = Vector3.ClampMagnitude(push * strength, maxPush);
                transform.position += push * Time.deltaTime;
            }
        }
    }
}
