using PurrNet.Cheetah;
using UnityEngine;

// Turned by the script on its own object, which is under a PurrRigidbody2D's, with a panel 2 meters along it
public class Door : SimulatedIdentity
{
    public int ticks;
    public bool shut, open; // Whether the panel is where it was, and where a quarter turn takes it

    [Simulate]
    void Swing()
    {
        ticks += 1;
        if (ticks == 5) transform.localRotation = Quaternion.Euler(0, 0, 90);
        if (ticks == 10) transform.localRotation = Quaternion.identity;
    }

    [Simulate, After(nameof(Swing))]
    void Look()
    {
        shut = Physics2D.OverlapPoint(transform.position + new Vector3(2, 0, 0)) != null;
        open = Physics2D.OverlapPoint(transform.position + new Vector3(0, 2, 0)) != null;
    }
}
