// Plain C# that reads and writes a PurrRigidbody, as a HUD or a debug script does: the package's own class answers
// each read from the match's body and leaves each write undone (Runtime/Api/PurrRigidbody.cs), so the post-processor
// has nothing to make of its calls and leaves each as compiled; and a simulated class whose own [Simulate] method
// reaches its PurrRigidbody, which is lowered and never runs as C#, as is one whose methods are its event
// interfaces' (Tests/Bodies.cs checks each).

using PurrNet.Cheetah;
using UnityEngine;

namespace Gauged
{
    public class Gauge : MonoBehaviour
    {
        public PurrRigidbody watched;
        public PurrHingeJoint hinge;
        public PurrFixedJoint weld;
        public PurrConfigurableJoint configured;
        public PurrWheelCollider wheel;
        public float rpm, radius, motor, slip, force, stiffness, wheelMass;
        public bool grounded, on;
        public Vector3 wheelAt, touches;
        public float hingeAngle, hingeSpeed;
        public Vector3 hingeForce, hingeTorque, weldForce, weldTorque, configuredForce;
        public Vector3 speed, spin, at, oldSpeed, center;
        public Quaternion turned;
        public bool kinematic, falls, asleep, automatic;
        public float damping, turning, oldDamping, mass, top;

        public void Read()
        {
            speed = watched.linearVelocity;
#pragma warning disable CS0618 // Unity's old names, which a project written before Unity 6 still has
            oldSpeed = watched.velocity;
            oldDamping = watched.drag;
#pragma warning restore CS0618
            spin = watched.angularVelocity;
            at = watched.position;
            turned = watched.rotation;
            asleep = watched.IsSleeping();
            automatic = watched.automaticCenterOfMass;
            center = watched.centerOfMass;
            Own();
        }

        // What an object no match has answers from its own fields, as the Inspector shows them
        public void Own()
        {
            speed = watched.linearVelocity;
            kinematic = watched.isKinematic;
            falls = watched.useGravity;
            damping = watched.linearDamping;
            turning = watched.angularDamping;
            mass = watched.mass;
            top = watched.maxAngularVelocity;
        }

        // ...and its 3D joints, what the match alone knows of each
        public void Joints()
        {
            hingeAngle = hinge.angle;
            hingeSpeed = hinge.velocity;
            hingeForce = hinge.currentForce;
            hingeTorque = hinge.currentTorque;
            weldForce = weld.currentForce;
            weldTorque = weld.currentTorque;
            configuredForce = configured.currentForce;
        }

        // ...and a wheel's, whose settings are the object's own where no match has it
        public void Wheel()
        {
            rpm = wheel.rpm;
            wheelMass = wheel.mass;
            motor = wheel.motorTorque;
            stiffness = wheel.sidewaysFriction.stiffness;
            grounded = wheel.isGrounded;
            on = wheel.GetGroundHit(out WheelHit hit);
            slip = hit.sidewaysSlip;
            force = hit.force;
            touches = hit.point;
        }

        // (a length is the match's by how large the object is, which only an object of Unity's says)
        public void OwnWheel()
        {
            radius = wheel.radius;
            wheelAt = wheel.center;
        }

        public void Drive()
        {
            wheel.motorTorque = 100;
            wheel.mass = 30;
            wheel.center = Vector3.up;
        }

        // ...and a car's
        public PurrCar car;
        public float throttle, steer, carSpeed, topSpeed;
        public bool handbrake;
        public CarDrive drive;

        public void Car()
        {
            throttle = car.throttle;
            steer = car.steer;
            handbrake = car.handbrake;
            carSpeed = car.speed;
            topSpeed = car.topSpeed;
            drive = car.drive;
        }

        public void Tune()
        {
            car.throttle = 1;
            car.topSpeed = 60;
            car.drive = CarDrive.All;
        }

        // ...and a 2D character's
        public PurrCharacterController2D runner;
        public float groundSpeed, slopeLimit;
        public bool stands;

        public void Runner()
        {
            groundSpeed = runner.groundSpeed;
            slopeLimit = runner.slopeLimit;
            stands = runner.isGrounded;
        }

        public void Run()
        {
            runner.SimpleMove(3);
            runner.slopeLimit = 30;
        }

        public void Push()
        {
            watched.AddForce(Vector3.up);
            watched.AddForce(Vector3.up, ForceMode.Impulse);
            watched.AddForce(0, 1, 0);
            watched.AddTorque(1, 0, 0, ForceMode.VelocityChange);
            watched.linearVelocity = Vector3.up;
            watched.isKinematic = true;
            watched.mass = 2;
            watched.MovePosition(Vector3.up);
            watched.Sleep();
        }
    }

    public class Roller : SimulatedIdentity
    {
        public Vector3 seen;

        [Simulate]
        void Roll()
        {
            var rb = GetComponent<PurrRigidbody>();
            seen = rb.linearVelocity;
            rb.AddForce(Vector3.forward);
        }
    }

    // ...and one whose tick and first moment use `[Simulate]` and `[On<Events.Spawned>]`:
    // lowered as Roll is, and left as compiled
    public class Spinner : SimulatedIdentity
    {
        public Vector3 seen, first;

        [Simulate] public void OnTick()
        {
            var rb = GetComponent<PurrRigidbody>();
            seen = rb.linearVelocity * Match.deltaTime;
            rb.AddForce(Vector3.forward);
        }

        [On<Events.Spawned>] public void OnSpawned()
        {
            first = GetComponent<PurrRigidbody>().linearVelocity;
        }
    }
}
