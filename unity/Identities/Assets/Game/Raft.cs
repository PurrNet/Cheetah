using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Nothing is above a raft, so its place in the world is its own: `Float` writes `transform.position` and still
    // runs across threads, and nothing is said of the line anywhere.
    public class Raft : SimulatedIdentity
    {
        public Vector3 drift;

        [Simulate]
        void Float() => transform.position += drift * Match.deltaTime;
    }
}
