using PurrNet.Cheetah;
using UnityEngine;

// "localPlace" and "above", which only another class asks: its own code has the world's place
public class Target : SimulatedIdentity
{
    [Simulate] public void OnTick() => transform.position += Vector3.up;
}
