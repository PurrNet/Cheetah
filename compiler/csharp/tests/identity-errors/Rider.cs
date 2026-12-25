using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Rider : SimulatedIdentity
{
    public float speed;

    [Simulate]
    void Ride() => GetComponent<Body>().velocity *= speed;
}
