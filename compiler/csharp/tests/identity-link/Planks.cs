// Links that code makes: all of an object's at once, and in Unity's words, one component at a time.

using System.Collections.Generic;
using PurrNet.Cheetah;
using Unity.AI.Navigation;
using UnityEngine;
using UnityEngine.AI;

public class Planks : SimulatedIdentity
{
    public List<Vector3> ends = new List<Vector3>();
    public Planks other;
    public Ladder far;
    public bool lays, lifts, adds, more, falls, joins, closes;
    public Navigation.Link spare;

    [On<Events.Spawned>]
    void Starts()
    {
        ends.Add(Vector3.right * 3);
        ends.Add(Vector3.right * 3 + Vector3.forward);
        other = this;
    }

    [Simulate]
    void Lays()
    {
        if (!lays)
            return;
        lays = false;
        var links = new List<Navigation.Link>();
        foreach (var end in ends)
            links.Add(new Navigation.Link { startPoint = Vector3.zero, endPoint = end, width = 2, bidirectional = false });
        var last = new Navigation.Link();
        last.area = 2;
        last.costModifier = 5;
        last.autoUpdate = true;
        last.startTransform = other.transform;
        last.agentType = "Large";
        if (last.endPoint.z > 2 && last.activated && last.startTransform != null)
            links.Add(last);
        links.Add(default);
        links.Add(spare);
        Navigation.SetLinks(this, links);
        if (far != null)
            Navigation.SetLinks(far.entity, new List<Navigation.Link> { new Navigation.Link { activated = false, endTransform = transform } });
    }

    [Simulate]
    void Lifts()
    {
        if (!lifts)
            return;
        lifts = false;
        Navigation.SetLinks(this, new List<Navigation.Link>());
    }

    // ...one as Unity's comes
    [Simulate]
    void Adds()
    {
        if (!adds)
            return;
        adds = false;
        gameObject.AddComponent<NavMeshLink>();
    }

    // ...and Unity's older one, from one object to another
    [Simulate]
    void Joins()
    {
        if (!joins)
            return;
        joins = false;
        var made = gameObject.AddComponent<OffMeshLink>();
        made.startTransform = transform;
        made.endTransform = other.transform;
        made.costOverride = 4;
    }

    // Every one of an object
    [Simulate]
    void Closes()
    {
        if (!closes)
            return;
        closes = false;
        foreach (var each in GetComponentsInChildren<NavMeshLink>())
            each.activated = false;
    }

    // ...and set in the lines after, as Unity code does: each is another
    [Simulate]
    void More()
    {
        if (!more)
            return;
        more = false;
        foreach (var end in ends)
        {
            var link = gameObject.AddComponent<NavMeshLink>();
            link.startPoint = Vector3.zero;
            link.endPoint = end;
            link.width = 1;
            link.costModifier = 2;
        }
    }

    [Simulate]
    void Falls()
    {
        if (!TryGetComponent(out NavMeshLink mine))
            return;
        if (falls)
            Destroy(mine);
        falls = false;
    }
}
