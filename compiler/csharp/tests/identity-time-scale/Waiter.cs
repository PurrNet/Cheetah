// What waits under the match's scale: `WaitForSeconds`, `Invoke` and `InvokeRepeating` count the match's scaled time,
// so a pause holds them; `WaitForFixedUpdate` waits for a tick with the fixed step; `yield return null` and
// `WaitForSecondsRealtime` go on by the ticks' own time. Each stamps the waiter's age, which its Update counts.

using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Waiter : SimulatedIdentity
{
    public float wait = 0.1f;
    public int age, secondsAt, fieldAt, fixedAt, realAt, nullAt, invokedAt, repeats, lastRepeatAt;

    [Simulate]
    void Update()
    {
        age += 1;
        if (age == 1)
        {
            StartCoroutine(Seconds()); // expect: PCS0915
            StartCoroutine(Fixed()); // expect: PCS0915
            StartCoroutine(Real()); // expect: PCS0915
            Invoke(nameof(Later), 0.1f);
            InvokeRepeating(nameof(Repeat), 0.1f, 0.1f);
        }
    }

    IEnumerator Seconds()
    {
        yield return new WaitForSeconds(0.1f);
        secondsAt = age;
        // A number the Inspector gives, worked out as the game runs
        yield return new WaitForSeconds(wait);
        fieldAt = age;
    }

    IEnumerator Fixed()
    {
        yield return null;
        nullAt = age;
        yield return new WaitForFixedUpdate();
        fixedAt = age;
    }

    IEnumerator Real()
    {
        yield return new WaitForSecondsRealtime(0.1f);
        realAt = age;
    }

    void Later() => invokedAt = age;

    void Repeat()
    {
        repeats += 1;
        lastRepeatAt = age;
    }
}
