using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // A lift as Unity's tutorials write a moving platform: a kinematic PurrRigidbody its code sends with MovePosition and
    // turns with MoveRotation, which goes there over the step, pushing what's
    // on it, and is still after. From its twentieth tick to its fifty-ninth it's sent 2.5 cm up a tick, a meter in all;
    // from its seventieth to its eighty-ninth it's turned 4.5 degrees more about y a tick, a quarter in all. How fast it
    // was going as each tick began is kept, and how far that is a tick as it rises
    public class Lift : SimulatedIdentity
    {
        public int ticks;
        public Vector3 speed, rising;
        PurrRigidbody rb;

        void Awake()
        {
            rb = GetComponent<PurrRigidbody>();
        }

        [Simulate]
        void Carry()
        {
            ticks += 1;
            speed = rb.linearVelocity;
            if (ticks == 40) rising = speed * Match.deltaTime;
            if (ticks >= 20 && ticks < 60)
                rb.MovePosition(rb.position + Vector3.up * 0.025f);
            if (ticks >= 70 && ticks < 90)
                rb.MoveRotation(Quaternion.Euler(0, 4.5f * (ticks - 69), 0));
        }
    }
}
