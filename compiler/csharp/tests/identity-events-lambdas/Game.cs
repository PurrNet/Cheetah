using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Turns", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

// What a TurnManager sends its own entity when its player dies
public struct Lost : IEvent { }

// A static helper handed a TurnManager
public static class Rules
{
    public static void Announce(TurnManager manager) => manager.Defeated();
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var player = Spawn(new Combatant()).GetComponent<Combatant>();
        var ally = Spawn(new Combatant { hp = 9 }).GetComponent<Combatant>();
        Spawn(new TurnManager { player = player, ally = ally });
    }
}
