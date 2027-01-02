using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Drops the ball of the project's package in the Packaged scene (Assets/Editor/PackagedSetup.cs)
    public class Launcher : SimulatedIdentity
    {
        public PurrRigidbody ballPrefab;
        public PurrRigidbody ball;
        public int ticks;

        [On<Events.Spawned>]
        void OnSpawned() => ball = Instantiate(ballPrefab, transform.position, Quaternion.identity);

        [Simulate]
        void OnTick() => ticks += 1;
    }
}
