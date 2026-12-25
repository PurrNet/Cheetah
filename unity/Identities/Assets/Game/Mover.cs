using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Moves its entity: the simulation writes the entity's Transform each tick, which Unity's Transform shows
    public class Mover : SimulatedIdentity
    {
        public Vector3 velocity;
        public float travelled; // How far it has gone. No code of the game's reads it: another assembly's does (the tests')

        [Simulate]
        void Move()
        {
            transform.localPosition += velocity * Match.deltaTime;
            travelled += velocity.magnitude * Match.deltaTime;
        }
    }
}
