using PurrNet.Cheetah;
using UnityEngine;

// Another object's key read as a key: the keys its field can be. Nobody owns a Lever, so it reads the host's devices.
public class Lever : SimulatedIdentity
{
    public Door door;
    public int pulled;

    [Simulate] public void OnTick()                                            // expect: PCS0935
    {
        if (door != null && Input.GetKey(door.useKey)) pulled++;
    }
}
