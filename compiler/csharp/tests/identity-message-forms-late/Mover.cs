using PurrNet.Cheetah;
using UnityEngine;

// A simulated LateUpdate runs after every `Update` by its name, which `OnTick` is not: no tick of the game is
// said, and a `Start` is
public class Mover : SimulatedIdentity
{
    public float x;

    [On<Events.Spawned>]
    void Start() { x = 1; } // expect: PCS0584

    [Simulate]
    void Update() { x += 1; }
}
