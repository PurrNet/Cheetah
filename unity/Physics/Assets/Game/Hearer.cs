using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // What a script hears of the Hits scene's touches (Assets/Editor/HitsSetup.cs), on
    // a body's object and on its child collider's, each beside its twin of Unity's own (UnityHearer): a trigger's
    // messages, which PhysX sends to the trigger's object, the PurrRigidbody's object of what came in and the trigger's
    // PurrRigidbody's object, and a collision's, which it sends to the PurrRigidbody's object alone. A solid child collider's
    // object hears neither, in Unity or here, which the bake says. The tests hold the two to the same counts.
    public class Hearer : SimulatedIdentity
    {
        public int triggerEnters, triggerExits, collisionEnters, collisionExits;

        [On<Events.Touched>]
        void OnTriggerEnter(Collider other) => triggerEnters += 1;

        [On<Events.Parted>]
        void OnTriggerExit(Collider other) => triggerExits += 1;

        [On<Events.Touched>]
        void OnCollisionEnter(Collision collision) => collisionEnters += 1;

        [On<Events.Parted>]
        void OnCollisionExit(Collision collision) => collisionExits += 1;
    }
}
