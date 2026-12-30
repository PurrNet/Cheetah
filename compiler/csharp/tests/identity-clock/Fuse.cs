// A handler that waits, as a coroutine: every wait a `yield` says, once. Each stage stamps the fuse's age, which its
// Update counts a tick at a time, so a stamp is the tick the coroutine went on in.

using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Fuse : SimulatedIdentity
{
    public float wait = 0.3f, none;
    public int age, worked;
    public bool ready;
    public int began, afterConstant, afterField, afterNone, afterWorked, afterNull, afterFixed, afterUntil, afterTrue, afterWhile, afterInner, ended;
    public int litAt, burntAt, coolAt;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 2) entity.Send(new Lit());
        if (age == 20) ready = true;
    }

    // Unity's Start as a coroutine
    [On<Events.Spawned>]
    IEnumerator OnSpawned(Events.Spawned e)
    {
        began = age + 1;
        yield return new WaitForSeconds(0.5f);
        afterConstant = age;
        // A number the Inspector gives: it may be nothing, and Unity then waits a frame
        yield return new WaitForSeconds(wait);
        afterField = age;
        yield return new WaitForSeconds(none);
        afterNone = age;
        // Worked out once
        yield return new WaitForSeconds(Length());
        afterWorked = age;
        yield return null;
        afterNull = age;
        yield return new WaitForFixedUpdate();
        afterFixed = age;
        yield return new WaitUntil(() => ready);
        afterUntil = age;
        // True already: a tick later
        yield return new WaitUntil(() => ready && age > 0);
        afterTrue = age;
        yield return new WaitWhile(() => age < 23);
        afterWhile = age;
        // Another coroutine, to its end
        yield return Pause(2);
        afterInner = age;
        if (age > 0) yield break;
        ended = age;
    }

    float Length()
    {
        worked += 1;
        return 0.2f;
    }

    static IEnumerator Pause(int ticks)
    {
        for (int i = 0; i < ticks; i++)
            yield return null;
    }

    // A handler of the game's own event that waits
    [On<Lit>]
    IEnumerator OnLit(Lit lit)
    {
        litAt = age;
        for (int i = 0; i < 3; i++)
        {
            if (i == 2) yield return new WaitForSeconds(0.2f);
            else yield return null;
        }
        burntAt = age;
        // A constant that is nothing: Unity waits a frame, which is a tick
        yield return new WaitForSeconds(0);
        coolAt = age;
    }
}
