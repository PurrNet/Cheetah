using PurrNet.Cheetah;
using UnityEngine;

// A class that cancels and never asks `IsInvoking`: a count of cancels and no count of those waiting. What it
// invokes reads nothing of the class, and the call that waits is handed the class's component for its count.
public class Bell : SimulatedIdentity
{
    public int age;
    public int cancelAt;

    void Ding() => transform.localPosition += Vector3.up;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 1) Invoke(nameof(Ding), 0.2f);
        if (age == cancelAt) CancelInvoke();
    }
}
