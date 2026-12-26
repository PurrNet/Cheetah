using PurrNet.Cheetah;
using UnityEngine;

// Lowers its stick on its tenth tick, and raises it again on its hundredth: a blade is on in its own pose alone
public class Player : SimulatedIdentity
{
    public GameObject up, down;
    public bool raised = true;
    public int ticks;

    [Simulate]
    void OnTick()
    {
        ticks += 1;
        if (ticks == 10) raised = false;
        if (ticks == 100) raised = true;
        if (ticks >= 10) ApplyStick();
    }

    void ApplyStick()
    {
        up.SetActive(raised); // expect: PCS0938
        down.SetActive(!raised); // expect: PCS0938
    }
}
