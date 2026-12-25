using PurrNet.Cheetah;
using UnityEngine;

// A class that invokes nothing later and has no coroutine: there is nothing for it to cancel or stop.
public class Idle : SimulatedIdentity
{
    public int hp;

    [On<Hit>]
    void Asks(Hit hit)
    {
        CancelInvoke(); // expect: PCS0508
        StopAllCoroutines(); // expect: PCS0508
        // (Nothing waits, which is an answer)
        if (IsInvoking()) hp += 1;
    }
}
