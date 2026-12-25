using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// A unit that is selected and attacks: its own Update calls both.
public class Unit : SimulatedIdentity
{
    public bool selected;
    public int wounds;
    public Unit target;

    [Simulate]
    void OnTick()
    {
        if (wounds > 3)
            SetSelected(false);
        if (target == null && wounds > 0)
            Attack(this);
    }

    public void SetSelected(bool on)
    {
        selected = on;
    }

    [Command]
    public void RequestSetSelected(bool on, [Sender] PlayerID sender = default) => SetSelected(on);

    public void Attack(Unit other)
    {
        target = other;
    }

    [Command]
    public void RequestAttack(Unit other, [Sender] PlayerID sender = default) => Attack(other);
}
