using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // The simulated ball's landing: its OnCollisionEnter2D, marked, is the simulation's, sent as the ball lands on the
    // floor. What it was handed the first time
    // is kept, which the tests hold to what Unity's own 2D physics hands Unity's ball beside it (Landing2D).
    public class Lander2D : SimulatedIdentity
    {
        public int landings, contacts;
        public Vector2 relativeVelocity, normal;

        [On<Events.Touched2D>]
        void OnCollisionEnter2D(Collision2D collision)
        {
            landings += 1;
            if (landings > 1)
                return;
            relativeVelocity = collision.relativeVelocity;
            contacts = collision.contactCount;
            if (contacts > 0)
                normal = collision.GetContact(0).normal;
        }
    }
}
