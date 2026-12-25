// Another walker, whose own class moves it
using PurrNet.Cheetah;
using UnityEngine;

public class Runner : SimulatedIdentity
{
    public int told;

    [Simulate] public void OnTick() => GetComponent<CharacterController>().Move(Vector3.forward * Match.deltaTime);
}
