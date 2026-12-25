using Godot;
using PurrNet; // Importing both namespaces must leave Strike's PlayerID unambiguous.
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "EventsAndCommands", tickRate = 60)]

public struct Main : IScene { }
public struct Hit : IEvent { public int Damage; }

public struct RoundReset : IEvent { public int Health; }

public partial class Hero : SimulatedIdentity
{
    public int Hp = 10;

    [On<Events.PlayerJoined>]
    static void Joined(Events.PlayerJoined e)
    {
        Spawn(new Hero { Hp = e.Rejoined ? 5 : 10 }, new Owner { player = e.Player });
        Match.Send(new RoundReset { Health = 10 });
    }

    [On<Events.PlayerLeft>]
    static void Left(Events.PlayerLeft e)
    {
        foreach (var h in FindAll<Hero>())
            if (h.OwnerId == e.Player)
                h.QueueFree();
    }

    // This machine out of a match: its own event, with why
    [On<Events.Disconnected>, Local]
    static void Gone(Events.Disconnected gone)
    {
        if (gone.Reason == DisconnectReason.Denied) GD.Print(gone.Message);
    }

    [Dev, Command, WithOwnership]
    public void Heal(int amount) => Hp += amount;

    [Command, WithOwnership]
    public void Strike(int amount, [Sender] PlayerID sender = default)
    {
        Send(new Hit { Damage = amount });
    }

    [On<RoundReset>]
    void Begin(RoundReset r)
    {
        Hp = r.Health;
    }

    [On<Hit>]
    void OnHit(Hit h)
    {
        Hp -= h.Damage;
    }
}
