// Walked by SimpleMove at 3 m/s along x: as far as the match's own time goes, so nowhere while it is paused and half
// as far a tick at half speed.

using PurrNet.Cheetah;
using UnityEngine;

public class Strider : SimulatedIdentity
{
    public int ticks;
    CharacterController controller;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e) => controller = GetComponent<CharacterController>();

    [Simulate] public void OnTick()
    {
        ticks += 1;
        controller.SimpleMove(Vector3.right * 3);
    }
}
