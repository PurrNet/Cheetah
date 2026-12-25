using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // A fuse burns a tick and then reads its lamp. `Tend` starts the coroutine that waits for it, and a method that
    // starts one is kept on one thread while the schedule says tasks start one after another: the hint at the
    // `StartCoroutine` asks the schedule, as the hint about a place in the world does (PCS0915). The coroutine reads
    // another object after its wait, so the schedule also says what the task `Tend` starts reaches, under `Tend` and
    // after the methods: lines only a game that starts such a task has.
    public class Fuse : SimulatedIdentity
    {
        public Health lamp;
        public int age, lit;

        [Simulate]
        void Tend()
        {
            age += 1;
            if (age == 1) StartCoroutine(Burn());
        }

        IEnumerator Burn()
        {
            yield return null;
            lit = lamp.value;
        }
    }
}
