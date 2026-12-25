using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // What a test reads of a Walker's CharacterController, beside it on its object (the Controller scene): whether it's
    // grounded, how many times it came to the ground from the air, and where along z it last did, which is where a
    // walker that walked off a ledge landed, whatever tick it began to walk at. UnityWalker keeps the same of its own.
    public class Footing : SimulatedIdentity
    {
        public bool grounded;
        public int landings;
        public float landedAt;
        CharacterController controller;

        [On<Events.EarlySpawned>]
        void OnEarlySpawned(Events.EarlySpawned e)
        {
            controller = GetComponent<CharacterController>();
        }

        [Simulate] public void OnTick()
        {
            bool now = controller.isGrounded;
            if (now && !grounded)
            {
                landings += 1;
                landedAt = transform.position.z;
            }
            grounded = now;
        }
    }
}
