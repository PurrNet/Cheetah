using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Looks down over the ball each tick with Unity's Physics, in simulated code: the simulation's physics answers,
    // the ball where the last step left it,
    // the same on every machine. What it finds is kept in fields, for plain C# to read.
    public class Looker : SimulatedIdentity
    {
        public bool sees;
        public float below; // how far down the first thing met is
        public Vector3 seen; // the place of the body met (hit.transform)
        public Vector3 seenCollider; // the place of the collider met (hit.collider): the ball's own
        public int near; // how many bodies are within 2 meters of the floor's middle

        [Simulate]
        void Look()
        {
            sees = Physics.Raycast(transform.position, Vector3.down, out RaycastHit hit, 30f);
            if (sees)
            {
                below = hit.distance;
                seen = hit.transform.position;
                seenCollider = hit.collider.transform.position;
            }
            near = Physics.OverlapSphere(Vector3.zero, 2f).Length;
        }
    }
}
