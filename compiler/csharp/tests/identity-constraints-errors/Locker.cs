// A Rigidbody's constraints in the forms that stay refused, each with what to write: another object's body as the tick
// started; a set inside an expression; `freezeRotation` set by an operator; `++` of Unity's bits.

using PurrNet.Cheetah;
using UnityEngine;

public class Locker : SimulatedIdentity
{
    public PurrRigidbody other;
    public int read;

    [Simulate]
    void Lock()
    {
        var rb = GetComponent<PurrRigidbody>();
        other.Previous().constraints = RigidbodyConstraints.FreezeAll; // expect: PCS0528
        read = (int)(rb.constraints = RigidbodyConstraints.FreezePositionY); // expect: PCS0533
        rb.freezeRotation |= read > 2; // expect: PCS0533
        rb.constraints++; // expect: PCS0533
    }
}
