// ...and asked by another object's, of one whose body another makes Static too

using PurrNet.Cheetah;
using UnityEngine;

public class Watcher : SimulatedIdentity
{
    public Holder boxed, still, stopped, scenery, bare;
    public bool boxedHas, stillHas, stoppedHas, sceneryHas, bareHas;
    public int ticks;

    [Simulate]
    void Asked()
    {
        boxedHas = boxed.GetComponent<PurrRigidbody2D>() != null;
        stillHas = still.gameObject.GetComponent<PurrRigidbody2D>() != null;
        stoppedHas = stopped.GetComponent<PurrRigidbody2D>() != null;
        sceneryHas = scenery.GetComponent<PurrRigidbody2D>() != null;
        bareHas = bare.HasComponent<PurrRigidbody2D>();
    }

    [Simulate]
    void Stop()
    {
        ticks++;
        if (ticks != 2)
            return;
        var body = stopped.GetComponent<PurrRigidbody2D>();
        if (body != null)
            body.bodyType = RigidbodyType2D.Static;
    }
}
