using PurrNet.Cheetah;
using UnityEngine;

// It uses its Transform, so an object without one is given one with it
public class Mover : SimulatedIdentity
{
    public float speed = 2;

    [Simulate]
    void Move() => transform.localPosition += Vector3.right * speed;
}
