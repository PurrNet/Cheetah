using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// Coroutines that wait for one another, started by their names and stopped while they wait, as its mode says (Unity's
// own run pins each: UnityStopsTests): one in another's frame (`yield return Inner();`) ends with it, and is no
// coroutine its name's stop finds; one started by its name and waited for (`yield return
// StartCoroutine(nameof(Inner));`) is one, which goes on when the one waiting for it is stopped, and whose stop leaves
// the one waiting waiting for ever.
public class Nest : SimulatedIdentity
{
    public int mode, age, innerRuns, innerDone, outerDone, heldDone;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 1)
        {
            StartCoroutine(nameof(Outer));
            StartCoroutine(nameof(Holder));
        }
        if (age != 2) return;
        if (mode == 1) StopCoroutine(nameof(Outer)); // expect: PCS0915
        if (mode == 2) StopCoroutine(nameof(Inner)); // expect: PCS0915
        if (mode == 3) StopCoroutine(nameof(Holder));
        if (mode == 4) StopAllCoroutines();
    }

    IEnumerator Outer()
    {
        yield return Inner();
        outerDone = age;
    }

    IEnumerator Holder()
    {
        yield return StartCoroutine(nameof(Inner));
        heldDone = age;
    }

    IEnumerator Inner()
    {
        innerRuns += 1;
        yield return new WaitForSeconds(0.3f);
        innerDone += 1;
    }
}
