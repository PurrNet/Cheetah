// The Arena again (../language is its twin, in static methods): a larger game where some components are simulated
// identities and some stay structs, beside everything the twin has: a namespace, queries whose rows hold identities,
// the World and Edit, events and handlers (local and verified), ordering, lists, results, generics and Unity's math.
// twin.txt has the test compare the two games' schedules. Health stays a struct here, reached on another entity with
// the World's own calls (`world.Edit(target, (ref Health health) => ...)`), which an identity's code may write beside
// its references (identity-references has those).

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using static PurrNet.Cheetah.Results;
using Debug = UnityEngine.Debug;

[assembly: Settings(title = "Arena", tickRate = 30)]

namespace Arena
{
    public enum Phase
    {
        Warmup,
        Playing = 5,
        Over,
    }

    public enum ParseError
    {
        Empty,
        NotANumber,
    }

    public static class Rules
    {
        public const int MaxHealth = 100;
        public const float Regen = MaxHealth / 20.0f;
    }

    public struct Money
    {
        public int cents;

        public static Money operator +(Money a, Money b) => new Money { cents = a.cents + b.cents };
        public static bool operator ==(Money a, Money b) => a.cents == b.cents;
        public static bool operator !=(Money a, Money b) => !(a == b);

        public override bool Equals(object other) => false;
        public override int GetHashCode() => cents;
    }

    public struct Health : IComponent
    {
        [Default(100f)] public float value;
        public int hits;

        public bool IsDead() => value <= 0;

        public void Hurt(float amount)
        {
            value -= amount;
            if (IsDead()) value = 0;
        }

        public float Half
        {
            get => value / 2;
        }
    }

    public struct Board : ISingleton
    {
        public Phase phase;
        public int points;
        public int mistakes;
        public string typed;
        public Dictionary<int, int> scores;
        public HashSet<int> seen;
        public Money purse;
        public int? last;
    }

    public struct Hit : IEvent
    {
        public Entity attacker;
        public int damage;
    }

    public struct Died : IEvent { }

    public struct Main : IScene { }

    // A row's fields are components, an identity's class among them
    public struct FighterRow : IRow
    {
        public Entity entity;
        public Body body;
        [Previous] public Health health;
    }

    [With<Fighter>]
    public struct BodyRow : IRow
    {
        public Entity entity;
        public Body body;
    }

    public static partial class Game
    {
        [On<Events.EarlySpawned>, With<Main>]
        static void Setup(Events.EarlySpawned spawned)
        {
            for (var i = 0; i < 3; i++)
                Spawn(new Body { position = new Vector2(i, 0) }, new Health(), new Fighter());
        }

        [Simulate]
        static void Advance(ref Board board)
        {
            switch (board.phase)
            {
                case Phase.Warmup:
                    board.phase = Phase.Playing;
                    break;
                case Phase.Playing:
                case Phase.Over:
                    break;
            }
            var label = board.phase switch
            {
                Phase.Warmup => "warmup",
                _ => "on",
            };
            board.typed = $"{label} {board.points:D3} {(int)board.phase}";
        }

        [Simulate, After(nameof(Advance))]
        static void Score(ref Board board)
        {
            board.points = ParseScore(board.typed).Or(0);
            if (Doubled(board.typed).Is(ParseError.NotANumber)) board.mistakes += 1;
            if (ParseScore(board.typed).TryGet(out var score)) board.last = score;
            var scores = board.scores;
            scores[board.points] = board.mistakes;
            if (scores.ContainsKey(3)) board.seen.Add(3);
            board.purse = board.purse + new Money { cents = 5 };
            board.last = Find(board.seen.Count, 2) ?? 0;
        }

        // The tick's clock with no parameter, in a static method too
        [Simulate]
        static void Regenerate(ref Health health) =>
            health.value = Mathf.Min(health.value + Rules.Regen * Match.deltaTime, Rules.MaxHealth);
    }
}
