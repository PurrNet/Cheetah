using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "A class a state", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        var guard = Spawn(new Guard { seesPlayer = true }).GetComponent<Guard>();
        Spawn(new Bell { guard = guard });
        Spawn(new Miner());
    }

    // Plays for the guard it is handed, not for the bell that calls it
    public static void Ring(Guard guard) => guard.PlayAlarm(1);
}
