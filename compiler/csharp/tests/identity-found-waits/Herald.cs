using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A `Start` that is a coroutine is a method the simulation runs itself, and its loop waits as any other's. So is
// the method `Invoke` calls later: it is handed the foes as of the tick it runs in.
public class Herald : SimulatedIdentity
{
    public int called, last, later;

    [On<Events.Spawned>]
    IEnumerator OnSpawned(Events.Spawned e)
    {
        Invoke(nameof(Later), 0.3f);
        foreach (var foe in FindAll<Foe>()) // expect: PCS0917
        {
            called += 1;
            if (foe != null) last = foe.rank;
            yield return new WaitForSeconds(0.2f);
        }
        last += 100;
    }

    void Later()
    {
        foreach (var foe in FindAll<Foe>())
            later += foe.rank;
    }
}
