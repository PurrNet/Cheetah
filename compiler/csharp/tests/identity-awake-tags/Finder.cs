using PurrNet.Cheetah;
using UnityEngine;

// Looks for the hero as it starts. In Unity every Awake of the objects made together has run, and made what it changes,
// before the first Start: the hero's tag is there for a finder made before the hero as for one made after it.
public class Finder : SimulatedIdentity
{
    public GameObject target;
    public int found;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        target = GameObject.FindWithTag("Player");
        if (target != null) found = 1;
    }
}
