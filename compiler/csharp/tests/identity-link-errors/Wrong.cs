// What the code of a NavMesh Link, and of those who cross, can't say in simulated code, each with what to write.

using System.Collections.Generic;
using PurrNet.Cheetah;
using Unity.AI.Navigation;
using UnityEngine;
using UnityEngine.AI;

public class Wrong : SimulatedIdentity
{
    public NavMeshLink bridge;
    public PurrNavMeshAgent walker;
    public float wide;
    public bool on;

    [Simulate]
    void Both(NavMeshLink mine)
    {
        on = mine.isActiveAndEnabled; // expect: PCS0533
    }

    // There's none without an object it's on
    [Simulate]
    void Made()
    {
        var made = new NavMeshLink(); // expect: PCS0533
    }

    [Simulate]
    void InPlace(NavMeshLink mine)
    {
        if ((mine.width = wide) > 1) on = false; // expect: PCS0533
    }

    [Simulate]
    void Turned(NavMeshLink mine)
    {
        if (mine.activated = on) wide = 1; // expect: PCS0533
    }

    // Unity's own name of what an agent says of its link
    [Simulate]
    void Kept()
    {
        OffMeshLinkData none = default; // expect: PCS0300
        on = none.valid;
    }

    // What a machine shows reads the match's link and changes nothing of it
    [View]
    void Shows(NavMeshLink mine)
    {
        mine.activated = false; // expect: PCS0553
    }

    [View]
    void Updates(NavMeshLink mine)
    {
        mine.UpdateLink(); // expect: PCS0553
    }

    [Simulate]
    void Asks()
    {
        on = bridge.activated && walker.isOnOffMeshLink;
    }

    [View]
    void Opens()
    {
        bridge.activated = false; // expect: PCS0553
    }

    [View]
    void Hides()
    {
        bridge.enabled = false; // expect: PCS0553
    }

    [View]
    void Moves()
    {
        bridge.UpdateLink(); // expect: PCS0553
    }

    [View]
    void Ends()
    {
        walker.CompleteOffMeshLink(); // expect: PCS0553
    }

    [View]
    void Closes(PurrNavMeshAgent agent)
    {
        agent.ActivateCurrentOffMeshLink(false); // expect: PCS0553
    }

    [View]
    void Lands(PurrNavMeshAgent agent)
    {
        agent.CompleteOffMeshLink(); // expect: PCS0553
    }

    [View]
    void Gives()
    {
        Navigation.SetLinks(this, new List<Navigation.Link>()); // expect: PCS0553
    }
}
