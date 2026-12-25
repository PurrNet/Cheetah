// Get-only properties that read a static the match keeps (`Bank.Money`): each is a function handed the static's
// singleton, as a method is, on its own entity and through a reference

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Properties that read a static", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Bank());
        var stall = Spawn(new Stall()).GetComponent<Stall>();
        Spawn(new Buyer { stall = stall });
    }
}
