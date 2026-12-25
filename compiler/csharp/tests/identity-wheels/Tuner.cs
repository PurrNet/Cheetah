// Every member of a wheel, by a class on the wheel's own object: its wheel is the component the method is handed.

using PurrNet.Cheetah;
using UnityEngine;

public class Tuner : SimulatedIdentity
{
    public int ticks;
    public float radius, distance, mass, damping, app, spring, stiffness, sprung, turning, spun, driven, braked, steered;
    public Vector3 center, at, point;
    public Quaternion turned;
    public bool on, limited, stands, onGround;
    public LayerMask left;
    public GameObject under;

    [Simulate]
    void Read()
    {
        var wheel = GetComponent<PurrWheelCollider>();
        radius = wheel.radius;
        distance = wheel.suspensionDistance;
        center = wheel.center;
        mass = wheel.mass;
        damping = wheel.wheelDampingRate;
        app = wheel.forceAppPointDistance;
        spring = wheel.suspensionSpring.spring + wheel.suspensionSpring.damper;
        stiffness = wheel.forwardFriction.stiffness + wheel.sidewaysFriction.extremumSlip;
        sprung = wheel.sprungMass;
        turning = wheel.rotationSpeed;
        spun = wheel.rpm;
        driven = wheel.motorTorque;
        braked = wheel.brakeTorque;
        steered = wheel.steerAngle;
        on = wheel.enabled;
        limited = wheel.suspensionExpansionLimited;
        left = wheel.excludeLayers;
        stands = wheel.isGrounded;
        wheel.GetWorldPose(out at, out turned);
        if (wheel.GetGroundHit(out var hit))
        {
            point = hit.point;
            onGround = hit.normal.y > 0.5f && hit.force > 0;
            under = hit.collider.gameObject;
        }
    }

    [Simulate]
    void Set()
    {
        ticks++;
        var wheel = GetComponent<PurrWheelCollider>();
        if (ticks == 1)
        {
            wheel.radius = 0.4f;
            wheel.suspensionDistance = 0.2f;
            wheel.center = new Vector3(0, 0.1f, 0);
            wheel.mass = 0;
            wheel.wheelDampingRate = 0;
            wheel.forceAppPointDistance = 0.1f;
            wheel.suspensionSpring = new JointSpring { spring = 20000, damper = 3000, targetPosition = 2 };
            var forward = wheel.forwardFriction;
            forward.stiffness = 2;
            wheel.forwardFriction = forward;
            wheel.sidewaysFriction = new WheelFrictionCurve { extremumSlip = 0.3f, extremumValue = 1, asymptoteSlip = 0.6f, asymptoteValue = 0.8f, stiffness = 1.5f };
            wheel.suspensionExpansionLimited = true;
            wheel.excludeLayers = 1 << 4;
            wheel.steerAngle = 400;
            wheel.ConfigureVehicleSubsteps(10, 8, 2);
        }
        else if (ticks == 2)
        {
            wheel.radius += 0.1f;
            wheel.suspensionDistance *= 2;
            wheel.center += Vector3.up;
            wheel.steerAngle -= 350;
            wheel.mass = 20;
            wheel.sprungMass = 100;
            wheel.rotationSpeed = 90;
        }
        else if (ticks == 3)
        {
            wheel.ResetSprungMasses();
            wheel.enabled = false;
        }
        else if (ticks == 4)
            wheel.enabled = !wheel.enabled;
    }
}
