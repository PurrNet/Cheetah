using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// One pointer for the whole match: a right click marks the point it lands on, for a coin
public class Pointer : SimulatedIdentity
{
    public static Pointer Current;
    public Camera view;
    public Vector3 marked;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        Current = this;
    }

    void Update()
    {
        if (Input.GetMouseButtonDown(1) && Physics.Raycast(view.ScreenPointToRay(Input.mousePosition), out RaycastHit hit))
            Mark(hit);
    }

    [Command]
    void Mark(RaycastHit under, [Sender] PlayerID sender = default)
    {
        Purse.Coins -= 1;
        marked = under.point;
    }
}
