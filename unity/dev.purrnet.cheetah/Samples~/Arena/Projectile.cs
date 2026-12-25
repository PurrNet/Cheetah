using PurrNet.Cheetah;
using UnityEngine;

namespace Arena
{
    // A shot. It hits the first player it meets, and ends at a wall, a pillar or after two seconds.
    // It is `partial` because it uses View(() => ...).
    public partial class Projectile : SimulatedIdentity
    {
        public float speed = 14;
        public float radius = 0.2f;
        public float lifetime = 2;
        public GameObject hitEffect; // a particle prefab: shown on each machine, never part of the match

        public float age;
        public Vector3 direction;
        public Player shooter;

        [Simulate]
        void Fly()
        {
            var step = speed * Match.deltaTime;
            if (Physics.SphereCast(transform.position, radius, direction, out RaycastHit hit, step))
            {
                var target = hit.transform.GetComponent<Player>();
                if (target != null && target != shooter) target.TakeHit(shooter);
                var point = hit.point;
                // Plain C# that runs once on each machine
                View(() => Instantiate(hitEffect, point, Quaternion.identity));
                Destroy(gameObject);
                return;
            }

            transform.position += direction * step;
            age += Match.deltaTime;
            if (age >= lifetime) Destroy(gameObject);
        }
    }
}
