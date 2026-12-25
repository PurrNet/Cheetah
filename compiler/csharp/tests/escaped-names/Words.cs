// The simulation's language has words C# has not (`component`, `parallel`, `fail`), and C#'s own `@if` is one of both:
// a field, an enum's member, a parameter, a local and what a loop or a pattern names may each be called one, and the
// game never knows.
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

namespace Gameplay.system
{
    public enum Gait
    {
        walk,
        parallel,
        @default,
    }

    public struct Rank : IComponent
    {
        public int system;
        public int component;
        public bool mut;
        public Gait indexed;
        public Pair with;

        public int Sum(int without) => component + with.fail + without;
        public void Reset() { component = 0; with.fail = 1; }
    }

    public struct Pair
    {
        public int fail;
        public int @else;
    }

    public partial class Runner : SimulatedIdentity
    {
        public int fail = 3;
        public Gait parallel = Gait.parallel;
        public List<int> await = new List<int>();
        public int system;
        public int singleton { get; private set; }

        [Simulate]
        void Run()
        {
            int component = fail + this.fail;
            foreach (var mut in await)
                component += mut;
            for (int indexed = 0; indexed < 2; indexed++)
                component += indexed;
            Find(out var with, without: 2);
            var (var, parallelTo) = (with, component);
            for (int without = 0; without < 2; without++)
                system += var;
            int Twice(int fail) => fail * 2;
            singleton = Twice(parallelTo) + await.Where(parallel => parallel > 1).Count();
            parallel = parallel == Gait.@default ? Gait.walk : Gait.@default;
            if (component > 4)
                View(() => Debug.Log(component + " " + nameof(component) + " " + fail));
            Move(component, @else: 1);
        }

        void Find(out int fail, int without) { fail = without + this.fail; }

        [Command, WithOwnership]
        void Move(int system, int @else) { fail = system + @else; }
    }

    public static class Ranks
    {
        public const int indexed = 3;

        [On<Events.EarlySpawned>, With<Main>]
        static void Fill() => Match.Spawn(new Runner { fail = 4, parallel = Gait.walk }, new Rank { component = 1, with = new Pair { fail = 2, @else = 3 } });

        [Simulate]
        static void Raise(ref Rank component)
        {
            component.system += indexed;
            component.with = new Pair { fail = component.Sum(without: 2), @else = component.with.@else };
            if (component.indexed == Gait.parallel)
                component.Reset();
            component.mut = !component.mut;
        }
    }
}
