// Two simulated classes in one file: the file's script is Enemy's, and no object can have Sidekick (PCS0526 now)

using PurrNet.Cheetah;

namespace Game
{
    public class Enemy : SimulatedIdentity
    {
        public float speed = 1;

        // What needs a Health beside each Enemy
        [Simulate]
        void Chase(Health health)
        {
            if (health.hp > 0) speed += 1;
        }

        // A simulated class inside another, which Unity gives no script: no object can have it either
        public class Inner : SimulatedIdentity
        {
        }
    }

    public class Sidekick : SimulatedIdentity
    {
    }
}
