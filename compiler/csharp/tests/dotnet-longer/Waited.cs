using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A coroutine written as a local function, beside the same as a method of the class; the match's clock read in one
public class Waited : SimulatedIdentity
{
    public int ticks, beats, beats2;
    public float clock, clock2;

    [Simulate]
    void Step()
    {
        IEnumerator Beat(int times)
        {
            for (int i = 0; i < times; i++)
            {
                beats++;
                yield return new WaitForSeconds(0.1f);
            }
        }
        void Count(float by) => clock += Match.deltaTime * by;

        ticks++;
        if (ticks == 2)
        {
            StartCoroutine(Beat(5)); // expect: PCS0915
            StartCoroutine(Beat2(5)); // expect: PCS0915
        }
        Count(2f);
        clock2 += Match.deltaTime * 2f;
    }

    IEnumerator Beat2(int times)
    {
        for (int i = 0; i < times; i++)
        {
            beats2++;
            yield return new WaitForSeconds(0.1f);
        }
    }
}
