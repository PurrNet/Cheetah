using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using Unity.AI.Navigation;
using UnityEngine;

// A bridge that's let down and pulled up: two links on one object, which nobody goes over while it's up. It has ropes of its own
// besides, which code gives it as it's pulled up
public class Bridge : SimulatedIdentity
{
    public NavMeshLink link, other;
    public bool open = true;
    [System.NonSerialized] public List<Navigation.Link> ropes = new List<Navigation.Link>();

    [Command]
    public void Pull([Sender] PlayerID sender = default)
    {
        open = !open;
#if UNITY_6000_0_OR_NEWER
        link.activated = open;
        other.activated = open;
#else // (The component has no `activated` before Unity 6)
        link.enabled = open;
        other.enabled = open;
#endif
        ropes.Clear();
        if (!open) ropes.Add(new Navigation.Link { startPoint = Vector3.zero, endPoint = Vector3.up * 9, endTransform = transform, activated = false, costModifier = 3, agentType = "Large" });
        Navigation.SetLinks(this, ropes);
    }
}
