// WaitForSeconds and Invoke at a scale, held against Unity's own (measured: a wait of 0.1 begun after a
// frame's Update went on 6 frames later at 1, 11 at 0.5 and 17 at 0.3; an Invoke of 0.1 5, 9 and 14). Both begin in
// the tick `startAt`, once the scale a command set is the match's, and keep how many ticks after that one each went on.

using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Stopwatch : SimulatedIdentity
{
    public int startAt = 6;
    public int age, secondsAfter, invokedAfter;

    [Simulate]
    void Update()
    {
        age += 1;
        if (age == startAt)
        {
            StartCoroutine(Seconds()); // expect: PCS0915
            Invoke(nameof(Later), 0.1f);
        }
    }

    IEnumerator Seconds()
    {
        yield return new WaitForSeconds(0.1f);
        secondsAfter = age - startAt;
    }

    void Later() => invokedAfter = age - startAt;
}
