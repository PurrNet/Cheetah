using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// One placer for the whole match: a key picks the kind of block, and a click places one where the mouse points, paid
// from the purse
public class Placer : SimulatedIdentity
{
    public static Placer Current;
    public Camera view;
    public int cost = 3;
    public int kind = 1;
    public int placed;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        Current = this;
    }

    void Update()
    {
        if (Input.GetKeyDown(KeyCode.Alpha2))
            Choose(2);
        if (Input.GetMouseButtonDown(0))
        {
            Ray ray = view.ScreenPointToRay(Input.mousePosition);
            if (Physics.Raycast(ray, out RaycastHit hit))
                PlaceAt(hit.point);
        }
    }

    [Command]
    void Choose(int chosen, [Sender] PlayerID sender = default)
    {
        kind = chosen;
    }

    [Command]
    public void PlaceAt(Vector3 at, [Sender] PlayerID sender = default)
    {
        if (Purse.Coins < cost)
            return;
        Purse.Coins -= cost;
        placed += kind;
    }
}
