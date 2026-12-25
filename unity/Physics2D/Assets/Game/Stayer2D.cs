using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // What a script hears of the Stays2D scene's touches that go on (Assets/Editor/StaysSetup2D.cs),
    // beside its twin of Unity's own (UnityStayer2D): when each Stay came, in ticks
    // it counts itself, against the tick of the Enter before it. The tests hold the two to the same.
    public class Stayer2D : SimulatedIdentity
    {
        public int ticks;
        public int enterAt = -1, firstStay = -1, lastStay = -1, stays, staySteps;
        public int triggerEnterAt = -1, triggerFirstStay = -1, triggerLastStay = -1, triggerStays;

        [Simulate]
        void OnTick() => ticks += 1;

        [On<Events.Touched2D>]
        void OnCollisionEnter2D(Collision2D collision)
        {
            if (enterAt < 0) enterAt = ticks;
        }

        [On<Events.Touched2D>]
        void OnCollisionStay2D(Collision2D collision)
        {
            if (firstStay < 0) firstStay = ticks;
            if (lastStay != ticks) staySteps += 1;
            lastStay = ticks;
            stays += 1;
        }

        [On<Events.Touched2D>]
        void OnTriggerEnter2D(Collider2D other)
        {
            if (triggerEnterAt < 0) triggerEnterAt = ticks;
        }

        [On<Events.Touched2D>]
        void OnTriggerStay2D(Collider2D other)
        {
            if (triggerFirstStay < 0) triggerFirstStay = ticks;
            triggerLastStay = ticks;
            triggerStays += 1;
        }
    }
}
