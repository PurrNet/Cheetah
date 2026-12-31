// A ladder, as a NavMesh Link: let down and pulled up, by a command and by a tick. And every member of a link, read and set.

using PurrNet.Cheetah;
using Unity.AI.Navigation;
using UnityEngine;

public class Ladder : SimulatedIdentity
{
    NavMeshLink link;
    public bool open;
    public bool asks, tunes, moves;
    public Transform raft;

    public Vector3 start, end;
    public float wide, costs;
    public int kind, type;
    public bool there, goes, both, along, busy, tied;
    [Local] public bool shown;
    [Local] public Vector3 drawn;

    void Awake() => link = GetComponent<NavMeshLink>();

    [Command, WithOwnership]
    public void Turn()
    {
        open = !open;
        link.activated = open;
    }

    // What it can be asked
    [Simulate]
    void Ask(NavMeshLink ladder)
    {
        if (!asks)
            return;
        start = ladder.startPoint;
        end = ladder.endPoint;
        wide = ladder.width;
        costs = ladder.costModifier;
        kind = ladder.area;
        there = ladder.enabled;
        goes = ladder.activated && !ladder.occupied;
        both = ladder.bidirectional;
        along = ladder.autoUpdate;
        busy = ladder.occupied;
        tied = ladder.startTransform != null || ladder.endTransform == raft;
    }

    // ...and told
    [Simulate]
    void Tune()
    {
        if (!tunes)
            return;
        tunes = false;
        var ladder = GetComponent<NavMeshLink>();
        ladder.startPoint = new Vector3(0, 0, -1);
        ladder.endPoint += Vector3.up * 2;
        ladder.width = 2;
        ladder.width += 0.5f;
        ladder.costModifier = 3;
        ladder.costModifier = -1;
        ladder.area = 2;
        ladder.area++;
        ladder.agentTypeID = -1372625422;
        type = ladder.agentTypeID;
        ladder.agentTypeID = 0;
        ladder.enabled = !ladder.enabled;
        ladder.activated = true;
        ladder.activated = !open;
        ladder.activated = open && there;
        ladder.activated &= there;
        ladder.bidirectional = false;
        ladder.autoUpdate = true;
        ladder.startTransform = raft;
        ladder.endTransform = transform;
        ladder.endTransform = null;
    }

    // One that stays where it was, brought along by hand
    [Simulate]
    void Moves()
    {
        if (!moves)
            return;
        transform.position += Vector3.right;
        link.UpdateLink();
    }

    [View]
    void Shows(NavMeshLink ladder)
    {
        shown = ladder.enabled && ladder.activated;
        drawn = ladder.endPoint;
    }
}
