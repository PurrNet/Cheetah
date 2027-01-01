using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Watcher : SimulatedIdentity
{
    public float range = 10;
    public int alarms;

    [ShouldPredict]
    bool SeesMe(PlayerID player)
    {
        if (!Physics.Raycast(transform.position, transform.forward, out var hit, range)) return false;
        return hit.collider.TryGetComponent(out Hero seen) && seen.who == player;
    }

    [ShouldPredict]
    bool IsNear(PlayerID player)
    {
        foreach (var near in Physics.OverlapSphere(transform.position, range))
            if (near.TryGetComponent(out Hero hero) && hero.who == player) return true;
        return false;
    }

    [Simulate]
    void Count()
    {
        if (Physics.Raycast(transform.position, transform.forward, out var hit, range)) alarms++;
    }
}
