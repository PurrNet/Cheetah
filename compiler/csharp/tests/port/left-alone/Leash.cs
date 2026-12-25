using UnityEngine;

// Slows the spinner each frame, after the frame's other scripts: a LateUpdate that changes another script's state,
// which is the game's, so it is ported.
public class Leash : MonoBehaviour
{
    public Spinner spinner;

    void LateUpdate()
    {
        spinner.degreesPerSecond -= 1f;
    }
}
