using PurrNet.Cheetah;
using UnityEngine;

// Turned by the script on its own object, which is under a PurrRigidbody's, with a panel 2 meters along it
public class Door : SimulatedIdentity
{
    public int ticks;
    public bool shut, open; // Whether a ray meets the panel where it was, and where a quarter turn takes it

    [Simulate]
    void Swing()
    {
        ticks += 1;
        if (ticks == 5) transform.localRotation = Quaternion.Euler(0, 90, 0);
        if (ticks == 10) transform.localRotation = Quaternion.identity;
    }

    [Simulate, After(nameof(Swing))]
    void Look()
    {
        shut = Physics.Raycast(transform.position + new Vector3(2, 5, 0), Vector3.down, 10f);
        open = Physics.Raycast(transform.position + new Vector3(0, 5, -2), Vector3.down, 10f);
    }
}
