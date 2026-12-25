using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // On a wheel's own object: simulated code and a [View] are each handed the wheel beside them, which the editor adds
    // with the class
    public class Skid : SimulatedIdentity
    {
        public float slip;
        public bool onGround;
        [Local] public float shownRpm;

        [Simulate]
        void Feel(PurrWheelCollider wheel)
        {
            onGround = wheel.isGrounded;
            if (wheel.GetGroundHit(out WheelHit hit)) slip = Mathf.Max(slip, Mathf.Abs(hit.forwardSlip));
        }

        [View]
        void Shows(PurrWheelCollider wheel) => shownRpm = wheel.rpm;
    }
}
