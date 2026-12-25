// Another namespace's stops of the lantern's (Lantern.cs)

using PurrNet.Cheetah;
using UnityEngine;

namespace Hands
{
    public class Snuffer : SimulatedIdentity
    {
        public Lights.Lantern lantern;
        public int ticks;
        public bool asked;

        [Simulate]
        void Tick()
        {
            ticks += 1;
            asked = lantern.IsInvoking(); // expect: PCS0902 PCS0938
            if (ticks == 2) lantern.CancelInvoke();
            if (ticks == 4) lantern.StopCoroutine("Flicker"); // expect: PCS0915
            if (ticks == 6) lantern.StopAllCoroutines(); // expect: PCS0915
        }
    }
}
