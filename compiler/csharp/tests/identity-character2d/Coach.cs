// One that runs another object's character: through a field the Inspector fills, and those a search finds.

using PurrNet.Cheetah;
using UnityEngine;

public class Coach : SimulatedIdentity
{
    public PurrCharacterController2D runner;
    public int running, grounded;

    [Simulate]
    void Runs()
    {
        if (runner == null)
            return;
        runner.SimpleMove(-3);
        running = runner.groundSpeed < 0 ? 1 : 0;
    }

    [Simulate]
    void Counts()
    {
        grounded = 0;
        foreach (var each in FindObjectsByType<PurrCharacterController2D>(FindObjectsSortMode.None)) // expect: PCS0933
            if (each.isGrounded)
                grounded++;
    }
}
