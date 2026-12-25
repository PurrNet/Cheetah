using UnityEngine;

namespace Yard
{
    // Blaster's blast as Unity's own physics gives it: on its fortieth FixedUpdate, Unity's own AddExplosionForce of the
    // same four arguments on each of the crates it's given, which UnityOnlyPhysics keeps Unity's. Plain C#, which Unity
    // runs: no simulated class, and a Rigidbody of Unity's own, which nothing of the package touches.
    public class UnityBlaster : MonoBehaviour
    {
        public Rigidbody[] crates;
        public float force = 400f;
        public float radius = 8f;
        public float upwards = 1f;
        public bool blown;
        int steps;

        void FixedUpdate()
        {
            steps += 1;
            if (steps != 40)
                return;
            foreach (var crate in crates)
                crate.AddExplosionForce(force, transform.position, radius, upwards);
            blown = true;
        }
    }
}
