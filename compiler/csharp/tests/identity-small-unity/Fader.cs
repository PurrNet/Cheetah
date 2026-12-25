using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;
using Debug = UnityEngine.Debug;

// The small forms that are Unity's alone, with no spelling in static methods (the others are in ../identity-small):
// a coroutine's parameter the code assigns to, `Match.timeScale` read, and a log line handed the object it is about.
public class Fader : SimulatedIdentity
{
    public int ticks;
    public float fade, rate;
    public bool faded;

    // A parameter a coroutine counts down is kept across its waits
    IEnumerator Fade(int steps)
    {
        while (steps > 0)
        {
            steps -= 1;
            fade += 0.5f;
            yield return null;
        }
        faded = true;
    }

    [Simulate]
    void Tick()
    {
        ticks += 1;
        if (ticks == 2) StartCoroutine(Fade(3)); // expect: PCS0915
        // The match's clock runs at one speed
        rate = Match.timeScale;
        Debug.Log("tick", this);
        Debug.Log(ticks, gameObject);
        Debug.LogWarningFormat(this, "{0} of {1:F1}", ticks, rate);
    }
}
