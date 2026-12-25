using PurrNet.Cheetah;
using UnityEngine;

// A name of the class's own: nothing is said
public class Door : SimulatedIdentity
{
    public bool open;

    [On<Events.Spawned>]
    void Start() { open = true; }

    public bool OnSpawned() => open;
}
