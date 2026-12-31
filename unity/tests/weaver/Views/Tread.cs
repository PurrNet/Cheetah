// Handed the wheel its object is, or the character, as a Gauge is its body, by a class whose code needs one there; and
// the same wheel in a field of its own

using PurrNet.Cheetah;
using UnityEngine;

namespace Views
{
    public class Tread : SimulatedIdentity
    {
        public static int Rolled;
        public static PurrWheelCollider Wheel;

        [View]
        void Rolls(PurrWheelCollider wheel)
        {
            Rolled++;
            Wheel = wheel;
        }

        // Its own wheel in a field that a line of the simulation gives it, which plain C# never runs, and reads
        PurrWheelCollider mine;

        [On<Events.EarlySpawned>]
        void Keep()
        {
            mine = GetComponent<PurrWheelCollider>();
        }

        public PurrWheelCollider Mine => mine;
    }

    public class Stride : SimulatedIdentity
    {
        [View]
        void Steps(PurrCharacterController controller)
        {
            Tread.Rolled += controller.isGrounded ? 1 : 0;
        }
    }

    public class Needle : SimulatedIdentity
    {
        public float at;

        [View]
        void Turns(PurrCar car) => at = car.speed;
    }

    public class Dash : SimulatedIdentity
    {
        public float at;

        [View]
        void Runs(PurrCharacterController2D controller) => at = controller.groundSpeed;
    }
}
