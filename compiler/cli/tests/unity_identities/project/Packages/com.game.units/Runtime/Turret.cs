using PurrNet.Cheetah;
using Unity.Mathematics;

namespace Units
{
    // A package's class, in an assembly of its own: its facts are a second file, its shapes numbered from its own first
    public class Turret : SimulatedIdentity
    {
        public float3 aim;
        public float range;
        public bool loud;

        [Simulate]
        void Aim() => range += 1;
    }
}
