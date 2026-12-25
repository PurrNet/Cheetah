using PurrNet.Cheetah;
using UnityEngine;

// Saved on Windows: a byte order mark and CRLF line endings, which the port keeps.
public class Counter : SimulatedIdentity
{
    public int count;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        count = 10;
    }

    [Simulate]
    void FixedUpdate()
    {
        count -= 1;
    }
}
