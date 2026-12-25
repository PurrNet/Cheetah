using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    public interface IDriven
    {
        int Steps { get; }
    }

    // Every kind of thing a struct can name of the match's objects, in an event this machine's own code hears
    // (PurrReferences: each is the object showing it, as a simulated class's own field is)
    public struct Named
    {
        public Driver driver;
        public IDriven through;
        public PurrRigidbody body;
        public PurrWheelCollider wheel, none;
        public Transform place;
        public GameObject shown;
        public Collider floor;
    }

    public struct Checked : IEvent
    {
        public Named named;
        public int step;
    }

    // Drives a car of the Wheels scene through the wheels the Inspector gave it, as a Unity car's script does (its twin's
    // is UnityDriver): the rear ones pull, the front ones steer, all four brake. What this machine shows of the front left
    // wheel is placed twice: by the wheel's own Wheel Mesh, and by hand.
    public class Driver : SimulatedIdentity, IDriven
    {
        public PurrWheelCollider frontLeft, frontRight, rearLeft, rearRight;
        public PurrWheelCollider outer; // The front wheel on the outside of the turn: the match's to say, none going straight
        public PurrRigidbody holds;     // ...and the body it holds up
        public Transform byHand;
        public int steps;
        public float farthestSlip;
        [Local] public Named heard;     // What the first Checked named, as this machine heard it
        [Local] public int heardAt;
        public int Steps => steps;

        [Simulate]
        void Drive()
        {
            steps++;
            float steer = Course.Steer(steps);
            frontLeft.steerAngle = frontRight.steerAngle = steer;
            outer = steer > 0 ? frontLeft : steer < 0 ? frontRight : default;
            holds = outer != null ? outer.attachedRigidbody : default;
            rearLeft.motorTorque = rearRight.motorTorque = Course.Motor(steps);
            frontLeft.brakeTorque = frontRight.brakeTorque = rearLeft.brakeTorque = rearRight.brakeTorque = Course.Brake(steps);
            if (frontLeft.GetGroundHit(out WheelHit hit))
            {
                farthestSlip = Mathf.Max(farthestSlip, Mathf.Abs(hit.sidewaysSlip));
                if (steps == Course.Rests)
                    entity.Send(new Checked { step = steps, named = new Named { driver = this, through = this, body = frontLeft.attachedRigidbody, wheel = frontLeft, place = transform, shown = gameObject, floor = hit.collider } });
            }
        }

        [On<Checked>, Local]
        void Heard(Checked e)
        {
            heard = e.named;
            heardAt = e.step;
        }

        [View]
        void Show()
        {
            frontLeft.GetWorldPose(out var position, out var rotation);
            byHand.SetPositionAndRotation(position, rotation);
        }
    }
}
