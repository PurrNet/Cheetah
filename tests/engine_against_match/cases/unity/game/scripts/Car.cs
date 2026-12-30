using PurrNet.Cheetah;
using UnityEngine;

// Drives a car of four wheels: gas, a turn, then the brakes
public class Car : SimulatedIdentity
{
    public PurrWheelCollider frontLeft, frontRight, rearLeft, rearRight;
    public float motor = 400, steer = 15, brake = 2000, gasUntil = 100, turnFrom = 60;
    public int ticks;
    public bool grounded;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        float gas = ticks < gasUntil ? motor : 0, stop = ticks < gasUntil ? 0 : brake, turn = ticks > turnFrom && ticks < gasUntil ? steer : 0;
        rearLeft.motorTorque = gas;
        rearRight.motorTorque = gas;
        frontLeft.steerAngle = turn;
        frontRight.steerAngle = turn;
        frontLeft.brakeTorque = stop;
        frontRight.brakeTorque = stop;
        rearLeft.brakeTorque = stop;
        rearRight.brakeTorque = stop;
        grounded = frontLeft.isGrounded && rearRight.isGrounded;
    }
}
