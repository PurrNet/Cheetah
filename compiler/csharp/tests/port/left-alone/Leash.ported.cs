using PurrNet.Cheetah;
using UnityEngine;

// Slows the spinner each frame, after the frame's other scripts: a LateUpdate that changes another script's state,
// which is the game's, so it is ported.
public class Leash : SimulatedIdentity
{
    public Spinner spinner;

    [Simulate]
    void LateUpdate()
    {
        spinner.degreesPerSecond -= 1f;
    }
}
