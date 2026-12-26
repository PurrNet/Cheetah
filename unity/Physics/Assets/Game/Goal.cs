using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // A trigger that counts what it is told of (Assets/Editor/PartsSetup.cs)
    public class Goal : SimulatedIdentity
    {
        public int enters, exits;

        [On<Events.Touched>] void OnTriggerEnter(Collider other) => enters += 1;
        [On<Events.Parted>] void OnTriggerExit(Collider other) => exits += 1;
    }
}
