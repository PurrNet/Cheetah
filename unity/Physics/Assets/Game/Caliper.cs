using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Says where a Jar is under its Shelf (Jar.cs)
    public class Caliper : SimulatedIdentity
    {
        public Jar jar;
        public Vector3 at;

        [Simulate] public void OnTick()
        {
            if (jar != null) at = jar.transform.localPosition;
        }
    }
}
