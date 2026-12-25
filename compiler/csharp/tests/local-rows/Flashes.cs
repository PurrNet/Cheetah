// Local code writes a row's local fields through `foreach (ref var f in rows)`: Purr's `query (mut Fighter fighter)`.

using UnityEngine;

namespace Flashes
{
    using PurrNet.Cheetah;
    using static PurrNet.Cheetah.Match;

    public struct Fighter : IComponent
    {
        public float health;
        [Local] public float flash;
    }

    public struct FighterRow : IRow
    {
        public Entity entity;
        public Fighter fighter;
    }

    public struct Main : IScene { }

    public static class Game
    {
        [On<Events.EarlySpawned>, With<Main>]
        static void Setup(Events.EarlySpawned spawned) => Spawn(new Fighter { health = 3 });

        [View, Native]
        static void Fade(Query<FighterRow> fighters)
        {
            foreach (ref var f in fighters)
                f.fighter.flash = Mathf.Max(0, f.fighter.flash - 0.1f);
        }

        [View, Native]
        static void FadeParallel(Query<FighterRow> fighters)
        {
            foreach (ref var f in fighters.Parallel())
                f.fighter.flash = Mathf.Max(0, f.fighter.flash - 0.1f);
        }

        [View, Native]
        static void FadeForEach(Query<FighterRow> fighters)
        {
            Parallel.ForEach(fighters, (ref FighterRow f) =>
            {
                f.fighter.flash = Mathf.Max(0, f.fighter.flash - 0.1f);
            });
        }
    }
}
