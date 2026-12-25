// What a method reaches through the methods its class's subclasses override: the hints that it runs on one thread, and
// how its reads through the World are written, are those of the class it runs for. The lowering and purrc's schedule
// alone: nothing runs this game.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Threads", tickRate = 50, maxPlayers = 2)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Unit());
        Spawn(new Harvester());
        Spawn(new Walker());
        Spawn(new Bomber());
        Spawn(new Gear());
    }
}
