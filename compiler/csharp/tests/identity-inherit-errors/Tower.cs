using PurrNet;
using PurrNet.Cheetah;

// Commands a class under changes: a player's command is one for every Tower, whatever its class
public class Tower : SimulatedIdentity
{
    public int level;

    [Command]
    public virtual void Upgrade() => level++; // expect: PCS0501

    // ...and what it calls that one overrides is its entity's class's
    [Command]
    public void Rebuild([Sender] PlayerID sender = default) => Reset();

    protected virtual void Reset() => level = 0;
}
