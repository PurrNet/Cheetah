using PurrNet.Cheetah;

// Commands a class under changes: a player's command is one for every Tower, whatever its class
public class Tower : SimulatedIdentity
{
    public int level;

    [Command]
    public virtual void Upgrade() => level++; // expect: PCS0501

    [Command]
    public void Rebuild() => Reset(); // expect: PCS0501

    protected virtual void Reset() => level = 0;
}
