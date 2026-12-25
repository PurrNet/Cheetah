using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// A struct component changed where `TryGetComponent` names it, and one taken, changed and given back
[assembly: Settings(title = "ComponentChanges", tickRate = 60)]

public struct Main : IScene { }
public struct Secret : IComponent { public int Code; }

public struct Energy : IComponent
{
    public int Left;
    public void Fill(int by) { Left += by; }
    public int Half() => Left / 2;
}

public partial class Vault : SimulatedIdentity
{
    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined)
    {
        Spawn(new Vault(), new Visibility(), new Energy { Left = 4 }, new Owner { player = joined.Player });
    }

    [On<Events.Spawned>]
    void Begin()
    {
        AddComponent(new Secret { Code = 7 });
    }

    [Command]
    public void Share([Sender] PlayerID sender = default)
    {
        if (TryGetComponent(out Visibility vis)) vis.Set<Secret>(Audience.All);
    }

    [Command]
    public void ShareEarly([Sender] PlayerID sender = default)
    {
        if (!TryGetComponent(out Visibility vis)) return;
        vis.Set<Secret>(Audience.All);
    }

    [Command]
    public void Hide([Sender] PlayerID sender = default)
    {
        var vis = GetComponent<Visibility>();
        vis.Reset<Secret>();
        AddComponent(vis);
    }

    [Command]
    public void Charge([Sender] PlayerID sender = default)
    {
        if (TryGetComponent(out Energy energy)) energy.Fill(2);
    }

    [Command]
    public void ChargeEarly([Sender] PlayerID sender = default)
    {
        if (!TryGetComponent(out Energy energy)) return;
        energy.Left = energy.Half();
    }

    [Command]
    public void Drain([Sender] PlayerID sender = default)
    {
        var energy = GetComponent<Energy>();
        energy.Left = 0;
        AddComponent(energy);
    }
}
