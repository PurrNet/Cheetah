// A car driven through its wheels, each on an object of its own under the car's: what the Inspector's fields hold is a
// reference to the entity with the wheel, set in an Edit of it, and what is read of one is the match's.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

[Serializable]
public class AxleInfo
{
    public PurrWheelCollider left, right;
    public bool motor, steering;
}

public class Driver : SimulatedIdentity
{
    public PurrWheelCollider frontLeft, frontRight;
    public PurrWheelCollider[] rear;
    public List<AxleInfo> axles;
    public float gas, turn, slip, speed;
    public bool braking;
    public int grounded;

    [On<Events.EarlySpawned>]
    void Axled()
    {
        rear = new PurrWheelCollider[2];
        axles = new List<AxleInfo> { new AxleInfo { steering = true }, new AxleInfo { motor = true } };
    }

    // A wheel handed over by its own object: the front's left and right are 0 and 1, the back's 2 and 3
    public void Fit(int at, PurrWheelCollider wheel)
    {
        if (at == 0)
            frontLeft = wheel;
        else if (at == 1)
            frontRight = wheel;
        else
            rear[at - 2] = wheel;
        if (at % 2 == 0)
            axles[at / 2].left = wheel;
        else
            axles[at / 2].right = wheel;
    }

    [Simulate]
    void Drive()
    {
        frontLeft.motorTorque = gas * 1500; // expect: PCS0938
        frontRight.motorTorque = gas * 1500; // expect: PCS0938
        frontLeft.steerAngle = turn * 30;
        frontRight.steerAngle = turn * 30;
        foreach (var wheel in rear)
            wheel.brakeTorque = braking ? 3000 : 0; // expect: PCS0938
        if (frontLeft.GetGroundHit(out WheelHit hit)) // expect: PCS0902
            slip = hit.sidewaysSlip;
        speed = (frontLeft.rpm + frontRight.rpm) * 0.5f; // expect: PCS0902
    }

    // Unity's own car, by its axles
    [Simulate]
    void Axles()
    {
        foreach (var axle in axles)
        {
            if (axle.steering)
            {
                axle.left.steerAngle = turn * 20; // expect: PCS0938
                axle.right.steerAngle = turn * 20; // expect: PCS0938
            }
            if (axle.motor)
            {
                axle.left.motorTorque += gas * 10;
                axle.right.motorTorque += gas * 10;
            }
        }
    }

    [Simulate]
    void Count()
    {
        grounded = 0;
        foreach (var wheel in GetComponentsInChildren<PurrWheelCollider>())
            if (wheel.isGrounded)
                grounded++;
    }
}
