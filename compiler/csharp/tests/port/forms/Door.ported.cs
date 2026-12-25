using PurrNet.Cheetah;
using UnityEngine;

// Opened once it is spawned, and it has a method of the name the handler would take
public class Door : SimulatedIdentity
{
    public bool open;

    [On<Events.Spawned>]
    void Start()
    {
        open = true;
    }

    public bool OnSpawned() => open;
}
