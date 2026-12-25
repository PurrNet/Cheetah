using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "C02CommandsOwnership", tickRate = 60)]

public struct Main : IScene { }

public partial class C02Target : SimulatedIdentity
{
    public int Amount;
    public float Scale;
    public bool Flag;
    public string Tag = "";
    public Vector3 Offset;
    public PlayerID SenderSeen;
    public int OwnerBumps;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new C02Target(), new PurrNet.Cheetah.Builtins.Transform { localPosition = new Vector3(0.0f, 1.0f, 0.0f) });
    }

    [Command]
    public void ApplyPayload(int amount, float scale, bool flag, string tag, Vector3 offset, [Sender] PlayerID sender = default)
    {
        Amount = amount;
        Scale = scale;
        Flag = flag;
        Tag = tag;
        Offset = offset;
        SenderSeen = sender;
    }

    [Command]
    public void Claim([Sender] PlayerID sender = default)
    {
        GiveOwnership(sender);
    }

    [Command, WithOwnership]
    public void BumpOwned()
    {
        OwnerBumps += 1;
    }

    [Command, WithOwnership]
    public void Release()
    {
        RemoveOwnership();
    }
}
