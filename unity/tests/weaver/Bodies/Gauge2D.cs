// Plain C# that reads a PurrRigidbody2D and the package's 2D joints, as a HUD or a debug script does: the package's own
// classes answer each read from the match's 2D body and joints (Runtime/Api/PurrRigidbody2D.cs, PurrJoint2D.cs), and
// the post-processor leaves each call as compiled (Tests/Bodies.cs checks each).

using PurrNet.Cheetah;
using UnityEngine;

namespace Gauged
{
    public class Gauge2D : MonoBehaviour
    {
        public PurrRigidbody2D watched;
        public PurrHingeJoint2D hinge;
        public PurrSliderJoint2D slider;
        public PurrWheelJoint2D wheel;
        public Vector2 speed, at, force;
        public float speedX, speedY, spin, turned, gravity, damping, turning, torque;
        public float hingeAngle, hingeSpeed, hingeReference, slid, sliding, wheelAngle, wheelSpin, wheelSlid, wheelSliding;
        public bool asleep, awake, simulated;
        public RigidbodyType2D kind;

        public void Read()
        {
            speed = watched.linearVelocity;
            speedX = watched.linearVelocityX;
            speedY = watched.linearVelocityY;
            spin = watched.angularVelocity;
            at = watched.position;
            turned = watched.rotation;
            kind = watched.bodyType;
            gravity = watched.gravityScale;
            damping = watched.linearDamping;
            turning = watched.angularDamping;
            asleep = watched.IsSleeping();
            awake = watched.IsAwake();
            simulated = watched.simulated;
        }

        // What an object no match has answers from its own fields, as the Inspector shows them
        public void Own()
        {
            speed = watched.linearVelocity;
            gravity = watched.gravityScale;
            simulated = watched.simulated;
        }

        public void Joints()
        {
            hingeAngle = hinge.jointAngle;
            hingeSpeed = hinge.jointSpeed;
            hingeReference = hinge.referenceAngle;
            force = hinge.reactionForce;
            torque = hinge.reactionTorque;
            slid = slider.jointTranslation;
            sliding = slider.jointSpeed;
            wheelAngle = wheel.jointAngle;
            wheelSpin = wheel.jointSpeed;
            wheelSlid = wheel.jointTranslation;
            wheelSliding = wheel.jointLinearSpeed;
        }
    }
}
