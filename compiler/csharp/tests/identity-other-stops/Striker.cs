using PurrNet.Cheetah;
using UnityEngine;

// Starts a coroutine of its target's, then stops or cancels what its mode says, on the target, in its third tick.
public class Striker : SimulatedIdentity
{
    public Target target;
    public int mode, age, pings;
    public bool before, after, any;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 1) target.Poke(this); // expect: PCS0904 PCS0938
        if (age != 3) return;
        if (mode == 1) target.StopCoroutine("Flash"); // expect: PCS0915
        if (mode == 2) target.StopAllCoroutines(); // expect: PCS0915
        if (mode == 3)
        {
            before = target.IsInvoking("Ring"); // expect: PCS0902
            target.CancelInvoke("Ring");
            after = target.IsInvoking("Ring"); // expect: PCS0902
            any = target.IsInvoking(); // expect: PCS0902
        }
        if (mode == 4) target.CancelInvoke();
        // Mode 5 stops nothing: `target.StopCoroutine("Ping")` of a `Ping` started by its call would end nothing, here
        // as in Unity, and is refused (identity-errors, Stops.cs)
    }
}
