using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A trigger that counts what it is told of (Assets/Editor/PartsSetup2D.cs)
    public class Goal2D : SimulatedIdentity
    {
        public int enters, exits;

        [On<Events.Touched2D>] void OnTriggerEnter2D(Collider2D other) => enters += 1;
        [On<Events.Parted2D>] void OnTriggerExit2D(Collider2D other) => exits += 1;
    }
}
