using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // What a member can be given (Crowd.Load): a component of its own, which Unity shows as one on its GameObject
    public struct Burden : IComponent
    {
        public int of; // The number of the member it was given to
        public float weight;
    }

    // One of a Crowd's: a simulated class with a few fields, as a unit of a game has, that stands still unless told
    // to walk, and then moves a little every tick
    public class Member : SimulatedIdentity
    {
        public int number;
        public bool walking;
        public int steps;
        public float health = 100;

        [Simulate]
        void Step()
        {
            if (!walking) return;
            steps += 1;
            transform.position += new Vector3(0, 0, 0.01f);
        }
    }
}
