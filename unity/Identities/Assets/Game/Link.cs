using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // One link of a chain. In the Chain prefab a link hangs under another, so a link's place in the world reads the
    // link above it, which the same method writes for that one: the schedule keeps `Drift` on one thread, and the
    // hint about its `transform.position` is said in the Console, in the Schedule window and in the IDE (PCS0900).
    public class Link : SimulatedIdentity
    {
        public Vector3 push;

        [Simulate]
        void Drift() => transform.position += push * Match.deltaTime;
    }
}
