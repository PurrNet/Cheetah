using Godot;
using PurrNet.Cheetah;

// Spawns a body for each player who joins and removes it when they leave. Restart is a [Command] that resets everything.
public partial class Arena : SimulatedIdentity
{
    [Export] public PackedScene PlayerScene;
    public int Joined;
    [Local] public int RestartViewCount;
    [Local] public int Announced;

    [On<Events.PlayerJoined>]
    void OnPlayerJoined(Events.PlayerJoined joined)
    {
        foreach (var theirs in FindAll<Player>())
            if (theirs.OwnerId == joined.Player) return;   // They came back, and still have it

        var at = Corner(Joined);
        var body = PlayerScene.Instantiate<Player>();
        body.Position = at;
        body.Quaternion = Basis.LookingAt(new Vector3(-at.X, 0f, -at.Z)).GetRotationQuaternion();
        body.Number = Joined;
        body.Home = at;
        body.GiveOwnership(joined.Player);
        AddSibling(body);
        Joined += 1;
    }

    [On<Events.PlayerLeft>]
    void OnPlayerLeft(Events.PlayerLeft left)
    {
        foreach (var body in FindAll<Player>())
            if (body.OwnerId == left.Player)
                body.QueueFree();
    }

    [Command]
    public void Restart([Sender] PlayerID sender = default)
    {
        View(() => { RestartViewCount += 1; });
        Announce(Joined);                      // a [ViewCall]: this machine's, as the View above, written once
        Scoreboard.CountRestart(Joined);       // ...and a static one, which runs on no node
        foreach (var body in FindAll<Player>())
            body.Send(new Restarted());
        foreach (var target in FindAll<Target>())
            target.Send(new Restarted());
        foreach (var crate in FindAll<Crate>())
            crate.Send(new Restarted());
    }

    [ViewCall] void Announce(int players) => Announced = players;

    public int GetRestartViewCount() => RestartViewCount;
    public int GetAnnounced() => Announced;

    Vector3 Corner(int i)
    {
        float x = i % 2 == 0 ? -9f : 9f;
        float z = i % 4 < 2 ? -5f : 5f;
        return new Vector3(x, 1f, z);
    }
}

// What no node shows: a static [ViewCall], called from the match's code and run on each machine after the tick
public static partial class Scoreboard
{
    public static int Restarts, Players;

    [ViewCall]
    public static void CountRestart(int players)
    {
        Restarts += 1;
        Players = players;
    }
}
