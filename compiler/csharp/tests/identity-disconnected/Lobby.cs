// Why this machine left a match, kept by the class that hears it in [Local] static fields, which are this machine's and
// are there with no match as with one: set in the handler, set by a method it hands the reason to, counted, and cleared as
// the next match is joined. `score` is the match's, in the same class, and the handler has no part of it. A menu's plain
// script reads them all.

using PurrNet;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Kept from Disconnected", tickRate = 50, maxPlayers = 2)]

public struct Main : IScene { }

public partial class Lobby : SimulatedIdentity
{
    public static int score = 3;

    [Local] public static DisconnectReason reason;
    [Local] public static string why = "";
    [Local] public static int left;
    [Local] public static bool joined;

    [Simulate]
    static void Tick() => score++;

    [On<Events.Connected>, Local]
    static void Came()
    {
        joined = true;
        why = "";
    }

    [On<Events.Disconnected>, Local]
    static void Gone(Events.Disconnected gone)
    {
        reason = gone.reason;
        Keep(Said(gone.reason, gone.message));
        left++;
        joined = false;
    }

    static void Keep(string message) => why = message;

    static string Said(DisconnectReason reason, string message) => reason == DisconnectReason.Kicked ? $"Kicked: {message}" : message;
}

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Lobby());
}
