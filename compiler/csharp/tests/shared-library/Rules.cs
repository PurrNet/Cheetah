using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Combat;

public struct Main : IScene { }
public struct Fighter : IComponent
{
    public Stats stats;
    public Kind kind;
}

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Match.Spawn(new Fighter());

    [Simulate]
    static void Tick(ref Fighter fighter)
    {
        fighter.stats = Combat.CreateStats(100);
        fighter.stats.health -= Combat.CalculateDamage(10, fighter.stats.armor);
        fighter.kind = Kind.Heavy;
    }
}
