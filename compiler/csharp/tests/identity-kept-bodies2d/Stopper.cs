// Another object's Rigidbody2D from its GetComponent, tested against null and stopped, as a checkpoint stops the player
// it puts back: the sled at (70, 0) slides along x at 3 meters a second from the start, with nothing to slow it, until
// the Stopper's fifth tick stops it; a method of the Stopper's own does it, handed the sled's object, which an overlap
// found. The Stopper asks the same of itself, which has no body: none, so nothing more is stopped.

using PurrNet.Cheetah;
using UnityEngine;

public class Stopper : SimulatedIdentity
{
    public GameObject sled;
    public int ticks, stopped;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (sled == null)
        {
            var near = Physics2D.OverlapCircle(new Vector2(70, 0), 0.25f);
            if (near != null)
                sled = near.gameObject;
        }
        if (ticks == 5 && sled != null)
        {
            Stop(sled);
            Stop(gameObject);
        }
    }

    void Stop(GameObject who)
    {
        PurrRigidbody2D rb = who.GetComponent<PurrRigidbody2D>();
        if (rb != null)
        {
            rb.velocity = Vector2.zero;
            stopped += 1;
        }
    }
}
