using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public struct EnemyRow : IRow { public Entity entity; public Enemy enemy; }

// Static ones, asked of each object that has what they take
public static class Rules
{
    [ShouldPredict]
    static bool Homing(Rocket rocket, Seeker seeker, PlayerID player) => seeker.target == player && rocket.speed > 1;

    [ShouldPredict, Without<Seeker>]
    static bool Near(Rocket rocket, PlayerID player)
    {
        foreach (var enemy in Match.FindAll<Enemy>())
            if (enemy.target == player && Vector3.Distance(enemy.transform.position, rocket.transform.position) < enemy.range)
                return true;
        return false;
    }

    [ShouldPredict]
    static bool Loot(PlayerID player, in Bounty bounty, Round round) => bounty.coins > round.number && !round.over;

    [ShouldPredict, With<Bounty>]
    static bool Rich(Entity entity, World world, PlayerID player) => world.Get<Bounty>(entity).coins > 10;

    [Dev, ShouldPredict]
    static bool Crowded(Enemy enemy, PlayerID player, Query<EnemyRow> all)
    {
        int near = 0;
        foreach (var row in all)
            if (row.enemy.target == player) near++;
        return near > 2;
    }
}
