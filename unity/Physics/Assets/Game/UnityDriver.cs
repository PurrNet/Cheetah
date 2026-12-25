using UnityEngine;

namespace Yard
{
    // Driver's twin on Unity's own physics: the same course through Unity's WheelColliders
    public class UnityDriver : MonoBehaviour
    {
        public WheelCollider frontLeft, frontRight, rearLeft, rearRight;
        public int steps;
        public float farthestSlip;

        void FixedUpdate()
        {
            steps++;
            frontLeft.steerAngle = frontRight.steerAngle = Course.Steer(steps);
            rearLeft.motorTorque = rearRight.motorTorque = Course.Motor(steps);
            frontLeft.brakeTorque = frontRight.brakeTorque = rearLeft.brakeTorque = rearRight.brakeTorque = Course.Brake(steps);
            if (frontLeft.GetGroundHit(out WheelHit hit))
                farthestSlip = Mathf.Max(farthestSlip, Mathf.Abs(hit.sidewaysSlip));
        }
    }
}
