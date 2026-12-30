using Godot;
using PurrNet;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Disconnected", tickRate = 60)]

public struct Main : IScene { }

// Why this machine left a match, kept where a menu's script reads it: [Local] static fields, set in the handler and by
// a method it calls. `Score` is the match's, in the same class
public partial class Lobby : SimulatedIdentity
{
    public static int Score;
    [Local] public static DisconnectReason Reason;
    [Local] public static string Why = "";

    [Simulate]
    static void Tick() => Score++;

    [On<Events.Disconnected>, Local]
    static void Gone(Events.Disconnected gone)
    {
        Reason = gone.Reason;
        Keep(gone.Message);
    }

    static void Keep(string message) => Why = message;
}

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Lobby());
}

public partial class Menu : Label
{
    public override void _Process(double delta) => Text = Lobby.Why;
}
