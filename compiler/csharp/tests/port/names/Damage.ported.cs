using System;
using PurrNet.Cheetah;
using UnityEngine;
using Math = System.Math;

// Hits harder the faster it goes, never less than one.
public class Damage : SimulatedIdentity
{
    public float speed;
    public int dealt;

    [Simulate]
    void FixedUpdate()
    {
        dealt = Math.Max(1, (int)Math.Round(speed * 2));
    }
}
