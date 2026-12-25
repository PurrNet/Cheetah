using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "C03EventsLocalVerified", tickRate = 60)]

public struct Main : IScene { }

public struct Pulse : IEvent
{
    public int Amount;
    public string Note;
}

public struct RoundChanged : IEvent
{
    public int Round;
}

public partial class C03Actor : SimulatedIdentity
{
    public static int JoinedCount;
    public static int LeftCount;
    public static int WorldRounds;

    public int Hits;
    public string LastNote = "";

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new C03Actor(), new PurrNet.Cheetah.Builtins.Transform());
    }

    [On<Events.PlayerJoined>]
    static void OnJoined(Events.PlayerJoined e)
    {
        JoinedCount += 1;
    }

    [On<Events.PlayerLeft>]
    static void OnLeft(Events.PlayerLeft e)
    {
        LeftCount += 1;
    }

    [Command]
    public void Trigger(int amount, string note, [Sender] PlayerID sender = default)
    {
        Send(new Pulse { Amount = amount, Note = note });
        Match.Send(new RoundChanged { Round = amount });
    }

    [On<Pulse>]
    void OnPulse(Pulse p)
    {
        Hits += p.Amount;
        LastNote = p.Note;
        View(() => GD.Print($"predicted {p.Amount}"));
        View(verified: true, () => GD.Print($"verified {p.Amount}"));
    }

    [On<RoundChanged>]
    static void OnRound(RoundChanged r)
    {
        WorldRounds += r.Round;
    }

    [On<Events.PlayerJoined>, Local]
    void OnJoinedLocal(Events.PlayerJoined e)
    {
        GD.Print($"joined predicted {e.Player}");
    }

    [On<Events.PlayerJoined>, Local, Verified]
    void OnJoinedVerified(Events.PlayerJoined e)
    {
        GD.Print($"joined verified {e.Player}");
    }

    [On<Events.PlayerLeft>, Local]
    void OnLeftLocal(Events.PlayerLeft e)
    {
        GD.Print($"left predicted {e.Player}");
    }

    [On<Events.PlayerLeft>, Local, Verified]
    void OnLeftVerified(Events.PlayerLeft e)
    {
        GD.Print($"left verified {e.Player}");
    }

    [On<Pulse>, Local]
    void OnPulseLocal(Pulse p)
    {
        GD.Print($"pulse local {p.Amount}");
    }

    [On<Pulse>, Local, Verified]
    void OnPulseVerified(Pulse p)
    {
        GD.Print($"pulse verified {p.Amount}");
    }
}
