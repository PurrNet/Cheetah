using Godot;
using PurrNet.Cheetah;

// Copied into DemoCSharp by the live C# tests alone: only the machine of the player it goes after predicts it. Age counts
// its ticks: on a client, one that is predicted is ahead of one that is as the server confirmed it (net_csharp.gd).
public partial class Hunter : SimulatedIdentity
{
    [Export] public int Seat; // Whom it goes after: the first who joins (the host), or the second
    public int Joined;
    public PlayerID Target;
    public int Age;

    [ShouldPredict]
    bool ChasesMe(PlayerID player) => Target == player;

    [On<Events.PlayerJoined>]
    void OnPlayerJoined(Events.PlayerJoined joined)
    {
        if (Joined == Seat) Target = joined.Player;
        Joined += 1;
    }

    [Simulate]
    void Grow() => Age += 1;

    public int GetAge() => Age;
}
