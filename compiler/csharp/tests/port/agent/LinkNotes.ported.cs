using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

public class LinkNotes : SimulatedIdentity
{
    public int jumps;

    public void Took(Navigation.OffMeshLinkData data)
    {
        if (data.valid && data.linkType == OffMeshLinkType.LinkTypeJumpAcross) jumps++;
    }

    [Simulate]
    void OnTick()
    {
        if (jumps > 10) jumps = 0;
    }
}
