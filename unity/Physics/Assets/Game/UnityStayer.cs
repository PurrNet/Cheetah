using UnityEngine;

namespace Yard
{
    // Stayer's twin on the Stays scene's objects that UnityOnlyPhysics keeps Unity's (Assets/Editor/StaysSetup.cs):
    // what PhysX sends, counted in its own steps the same way (FixedUpdate runs before each step, as the simulation's
    // [Simulate] method before the tick's events). Plain C#, which Unity runs.
    public class UnityStayer : MonoBehaviour
    {
        public int ticks;
        public int enterAt = -1, firstStay = -1, lastStay = -1, stays, staySteps;
        public int triggerEnterAt = -1, triggerFirstStay = -1, triggerLastStay = -1, triggerStays;

        void FixedUpdate() => ticks += 1;

        void OnCollisionEnter(Collision collision)
        {
            if (enterAt < 0) enterAt = ticks;
        }

        void OnCollisionStay(Collision collision)
        {
            if (firstStay < 0) firstStay = ticks;
            if (lastStay != ticks) staySteps += 1;
            lastStay = ticks;
            stays += 1;
        }

        void OnTriggerEnter(Collider other)
        {
            if (triggerEnterAt < 0) triggerEnterAt = ticks;
        }

        void OnTriggerStay(Collider other)
        {
            if (triggerFirstStay < 0) triggerFirstStay = ticks;
            triggerLastStay = ticks;
            triggerStays += 1;
        }
    }
}
