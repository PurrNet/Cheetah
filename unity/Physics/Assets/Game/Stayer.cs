using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // What a script hears of the Stays scene's touches that go on (Assets/Editor/StaysSetup.cs),
    // beside its twin of Unity's own (UnityStayer): when each Stay came, in ticks
    // it counts itself, against the tick of the Enter before it. The tests hold the two to the same.
    public class Stayer : SimulatedIdentity
    {
        public int ticks;
        public int enterAt = -1, firstStay = -1, lastStay = -1, stays, staySteps;
        public int triggerEnterAt = -1, triggerFirstStay = -1, triggerLastStay = -1, triggerStays;

        [Simulate]
        void OnTick() => ticks += 1;

        [On<Events.Touched>]
        void OnCollisionEnter(Collision collision)
        {
            if (enterAt < 0) enterAt = ticks;
        }

        [On<Events.Touched>]
        void OnCollisionStay(Collision collision)
        {
            if (firstStay < 0) firstStay = ticks;
            if (lastStay != ticks) staySteps += 1;
            lastStay = ticks;
            stays += 1;
        }

        [On<Events.Touched>]
        void OnTriggerEnter(Collider other)
        {
            if (triggerEnterAt < 0) triggerEnterAt = ticks;
        }

        [On<Events.Touched>]
        void OnTriggerStay(Collider other)
        {
            if (triggerFirstStay < 0) triggerFirstStay = ticks;
            triggerLastStay = ticks;
            triggerStays += 1;
        }
    }
}
