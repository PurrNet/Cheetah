// What the Either scene's Gun shoots (Muzzle.cs): an entity of the match's, a step along z a tick.

using PurrNet.Cheetah;
using UnityEngine;

namespace Either
{
    public class Slug : SimulatedIdentity
    {
        public int age;

        [Simulate]
        void Fly()
        {
            age += 1;
            transform.localPosition += Vector3.forward * 0.1f;
        }
    }
}
