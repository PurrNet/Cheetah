// One that drives other objects' cars: a field the Inspector fills, a list, another object's by GetComponent, and those a
// search finds; and which wheels a car drives, kept as a value of the class's own.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Bot : SimulatedIdentity
{
    public PurrCar target;
    public List<PurrCar> convoy;
    public GameObject other;
    public CarDrive wanted = CarDrive.All;
    public float speed, was, slowest;
    public int cars;

    [Simulate]
    void Drives()
    {
        if (target == null)
            return;
        target.throttle = 1;
        target.steer = Mathf.Clamp(speed, 0, 0.5f);
        if (target.drive != wanted) // expect: PCS0902
            target.drive = wanted;
        speed = target.speed; // expect: PCS0902
    }

    [Simulate]
    void Follows()
    {
        foreach (var car in convoy)
            car.throttle = -0.5f; // expect: PCS0938
        if (other != null && other.TryGetComponent(out PurrCar its))
            its.handbrake = true;
        was = target?.Previous().speed ?? 0;
    }

    [Simulate]
    void Counts()
    {
        cars = FindObjectsByType<PurrCar>(FindObjectsSortMode.None).Length; // expect: PCS0933
        slowest = 1000;
        foreach (var car in FindObjectsByType<PurrCar>(FindObjectsSortMode.None)) // expect: PCS0933
            slowest = Mathf.Min(slowest, car.speed);
    }
}
