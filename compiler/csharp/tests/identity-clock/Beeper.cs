// Methods called later, by their names: once, the next tick, and again and again. Each is a task of the entity's,
// which ends with it. Its Update starts no task itself (it sends its entity events), so it runs on every thread.

using PurrNet.Cheetah;
using UnityEngine;

public class Beeper : SimulatedIdentity
{
    public float delay = 0.3f;
    public int age, beeps, firstBeepAt, lastBeepAt, bangAt, soonAt;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 1)
        {
            Invoke(nameof(Bang), delay);
            Invoke("Soon", 0);
            InvokeRepeating(nameof(Beep), 0.2f, 0.5f);
        }
        if (age == 15) Destroy(gameObject);
    }

    void Bang() => bangAt = age;

    void Soon() => soonAt = age;

    void Beep()
    {
        beeps += 1;
        if (beeps == 1) firstBeepAt = age;
        lastBeepAt = age;
        Match.Send(new Beeped());
    }
}
