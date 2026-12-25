using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

// A struct component changed where `TryGetComponent` names it, and one taken, changed and given back; and an input
// whose `Sample` reads the devices with none declared
[assembly: Settings(title = "Struct components changed in an identity's code")]

public struct Main : IScene { }
public struct Secret : IComponent { public int code; }

public struct Energy : IComponent
{
    public int left;
    public void Fill(int by) { left += by; }
    public int Half() => left / 2;
}

public struct Controls : IInput
{
    public bool open;

    public void Sample()
    {
        open = Input.GetKey(KeyCode.E);
    }
}

public class Vault : SimulatedIdentity
{
    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined)
    {
        Spawn(new Vault(), new Visibility(), new Energy { left = 4 }, new Secret { code = 7 }, new Owner { player = joined.player });
    }

    [Simulate]
    void Open(Controls input)
    {
        if (!TryGetComponent(out Energy energy))
            return;
        if (input.open)
            energy.left -= 1;
    }

    [Command]
    public void Share([Sender] PlayerID sender = default)
    {
        if (TryGetComponent(out Visibility vis))
            vis.Set<Secret>(Audience.All);
    }

    [Command]
    public void ShareEarly([Sender] PlayerID sender = default)
    {
        if (!TryGetComponent(out Visibility vis))
            return;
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
    public void ChargeEarly([Sender] PlayerID sender = default)
    {
        if (!TryGetComponent(out Energy energy))
            return;
        energy.Fill(energy.Half());
    }

    [Command]
    public void Drain([Sender] PlayerID sender = default)
    {
        var energy = GetComponent<Energy>();
        energy.left = 0;
        AddComponent(energy);
    }
}
