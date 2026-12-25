using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;

public partial class Player : SimulatedIdentity
{
    public int number;
    public int pings;
    public Player ally;
    public Text label;

    public bool IsOwned => owner != default;

    [Simulate]
    void Tick()
    {
        if (IsOwned && this.owner == (ally?.owner ?? default))
            Send(new Ping { value = 1 });
        if (ally != null && ally.Previous().owner != default)
            ally.Send(new Ping { value = number });
        ally?.Send(new Ping { value = 2 });
        if (ally != null) ally.entity.Send(new Ping { value = 3 });
        View(() => { if (isOwner) label.text = "player " + owner.id; });
    }

    void NotifySelf()
    {
        if (owner != default) Send(new Ping { value = number });
    }

    [Command]
    public void Claim([Sender] PlayerID sender = default)
    {
        GiveOwnership(sender);
        Send(new Ping { value = 7 });
        NotifySelf();
    }

    [Command]
    public void Release([Sender] PlayerID sender = default)
    {
        if (owner == sender) RemoveOwnership();
    }

    [Command]
    public void HandOff([Sender] PlayerID sender = default)
    {
        if (ally != null && owner == sender)
        {
            ally.GiveOwnership(sender);
            RemoveOwnership();
        }
    }

    [On<Ping>]
    void OnPing(Ping p) => pings += p.value;

    [On<RoundReset>]
    void Begin(RoundReset r)
    {
        pings = r.round;
    }

    [On<Restarted>]
    void OnRestarted() => pings = 0;

    [View]
    void Show()
    {
        label.enabled = isOwner;
        label.text = owner.id.ToString();
    }

    [On<Ping>, Local]
    void ShowPing(Ping p)
    {
        if (isOwner) label.text = owner.id + ":" + p.value;
    }
}
