using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Messages sent", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    // A player with a hotbar, a Health and a Shield, and the target it hits, with a Health and an Armor (a Shield)
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var target = Spawn(new Health { hp = 50 }, new Armor { points = 30 }).GetComponent<Health>();
        Spawn(new Hotbar { other = target, healAmount = 4 }, new Health { hp = 10 }, new Shield { points = 8 });
    }
}
