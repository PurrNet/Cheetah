using PurrNet.Cheetah;
using UnityEngine;

// A lamp, a collider with no Rigidbody, that turns itself off in its third tick. Unity's queries leave out a collider
// whose object is off, and so do these: Probe's overlap around it finds it on the second tick and nothing once it's off,
// its body out of the package's world (Box3D.Off)
public class Lamp : SimulatedIdentity
{
    public int ticks;

    [Simulate] public void OnTick()
    {
        ticks += 1;
        if (ticks == 3)
            gameObject.SetActive(false);
    }
}
