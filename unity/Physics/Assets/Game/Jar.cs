using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Stands on a Shelf in a Rack, two GameObjects with no script, and rises by itself in the world. The match has the
    // places of those two, as a Caliper asks where a Jar is under its Shelf (ShelvesTests.cs)
    public class Jar : SimulatedIdentity
    {
        public float speed;
        public int ticks;

        [Simulate] public void OnTick()
        {
            ticks++;
            transform.position += new Vector3(0f, speed, 0f);
        }
    }
}
