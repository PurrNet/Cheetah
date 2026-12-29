// An agent that hands itself to the Shepherd as the match starts, as a scene made in code does (a baked one has the references
// its Inspector was given).

using PurrNet.Cheetah;
using UnityEngine;

public class Lent : SimulatedIdentity
{
    public Shepherd to;
    public int at;

    [On<Events.Spawned>]
    void Hand()
    {
        if (to == null)
            return;
        if (at == 0)
            to.dog = GetComponent<PurrNavMeshAgent>();
        else if (at == 1)
            to.flock.Add(GetComponent<PurrNavMeshAgent>());
        else
            to.other = gameObject;
    }
}
