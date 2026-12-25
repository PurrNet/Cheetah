using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // What a script hears of the Hits2D scene's touches (Assets/Editor/HitsSetup2D.cs),
    // on a body's object and on its child collider's, each beside its twin of Unity's own (UnityHearer2D): Unity's 2D
    // physics sends a collision's messages and a trigger's to the child collider's object and to the PurrRigidbody2D's. The
    // tests hold the two to the same counts.
    public class Hearer2D : SimulatedIdentity
    {
        public int triggerEnters, triggerExits, collisionEnters, collisionExits;

        [On<Events.Touched2D>]
        void OnTriggerEnter2D(Collider2D other) => triggerEnters += 1;

        [On<Events.Parted2D>]
        void OnTriggerExit2D(Collider2D other) => triggerExits += 1;

        [On<Events.Touched2D>]
        void OnCollisionEnter2D(Collision2D collision) => collisionEnters += 1;

        [On<Events.Parted2D>]
        void OnCollisionExit2D(Collision2D collision) => collisionExits += 1;
    }
}
