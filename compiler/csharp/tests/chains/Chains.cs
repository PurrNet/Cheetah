// LINQ in static methods: the twin of ../identity-chains, whose schedule must be this one's. A reference is an
// Entity here, read through the World, and the rows FindAll<Unit>() finds are a Query's.

using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Chains", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public struct Unit : IComponent
{
    public int hp;
    public float reach;
    public int team;
    public bool marked;
}

public struct UnitRow : IRow
{
    public Entity entity;
    public Unit unit;
}

public struct Marked : IRow
{
    public Entity entity;
}

public struct Squad : IComponent
{
    public List<int> scores;
    public List<Entity> units;
    public int ticks;
    public bool ready;
    public int alive, total, doubled, hpSum, evens, tripled, unitCount, team0, direct;
    public float reaches;
    public bool anyStrong, allAlive, has, hasDouble, hasNone, negative;
    public Entity firstHurt, lastAlive, weakest, strongest, lastStrong;
    public float nearestReach;
    public int firstScore, lastScore, tieFirst, tieLast, tieDown, tieDownLast, far, farLast;
    public int least, most;
    public float reach, nearest;
    public long big;
    public double wide;
    public int best, strongCount, strongSum, order, copyCount, arrayLength, rankedFirst, hits;
    public List<Entity> sorted;
    public List<int> ranked;
    public Entity sortedFirst, sortedLast;
    public int guarded, picked, either, within;
    public int above, over;
    public int found, foundLast, index, noIndex, bigs;
    public bool exists, every;
    public Entity hurt;
}

public static class Chains
{
    [Simulate]
    static void Count(ref Squad squad, Query<UnitRow> everyUnit, World world)
    {
        squad.ticks += 1;
        squad.ready = squad.ticks > 1;
        squad.alive = squad.units.Count(u => world.Get<Unit>(u).hp > 0); // expect: PCS0938
        squad.total = squad.scores.Sum();
        squad.doubled = squad.scores.Sum(s => s * 2);
        squad.hpSum = squad.units.Select(u => world.Get<Unit>(u).hp).Sum();
        int even = squad.scores.Count(s => s % 2 == 0);
        squad.evens = even;
        squad.tripled = squad.scores.Select(s => s * 3).Where(t => t > 10).Count();
        squad.unitCount = everyUnit.Count();
        squad.team0 = everyUnit.Count(u => u.unit.team == 0);
        squad.direct = squad.scores.Count() + squad.scores.First() + squad.scores.Last() + (squad.scores.Any() ? 100 : 0);
        squad.reaches = everyUnit.Sum(u => u.unit.reach);
    }

    [Simulate]
    static void Search(ref Squad squad, Query<UnitRow> everyUnit, World world)
    {
        squad.anyStrong = everyUnit.Any(u => u.unit.hp > 7);
        squad.allAlive = everyUnit.All(u => u.unit.hp > 0);
        squad.firstHurt = squad.units.FirstOrDefault(u => world.Get<Unit>(u).hp < 5); // expect: PCS0938
        squad.lastAlive = squad.units.LastOrDefault(u => world.Get<Unit>(u).hp > 0);
        squad.firstScore = squad.scores.First(s => s > 4);
        squad.lastScore = squad.scores.Where(s => s < 7).Last();
        squad.has = squad.scores.Contains(7) || squad.scores.Select(s => s * 2).Contains(8);
        squad.hasDouble = squad.scores.Select(s => s * 2).Contains(8);
        squad.hasNone = squad.scores.Select(s => s * 2).Contains(5);
        if (squad.scores.Any(s => s < 0))
            squad.negative = true;
        squad.weakest = everyUnit.Where(u => u.unit.hp > 0).OrderBy(u => u.unit.hp).Select(u => u.entity).FirstOrDefault();
        squad.strongest = everyUnit.OrderByDescending(u => u.unit.hp).Select(u => u.entity).First();
        squad.lastStrong = everyUnit.OrderBy(u => u.unit.hp).Select(u => u.entity).Last();
        squad.nearestReach = everyUnit.OrderBy(u => u.unit.reach).Select(u => u.unit.reach).First();
        squad.tieFirst = squad.scores.OrderBy(s => s / 4).First();
        squad.tieLast = squad.scores.OrderBy(s => s / 4).Last();
        squad.tieDown = squad.scores.OrderByDescending(s => s / 4).First();
        squad.tieDownLast = squad.scores.OrderByDescending(s => s / 4).Last();
        squad.far = squad.scores.OrderBy(s => Mathf.Infinity).First();
        squad.farLast = squad.scores.OrderByDescending(s => int.MinValue).Last();
    }

    [Simulate]
    static void Extremes(ref Squad squad, Query<UnitRow> everyUnit)
    {
        squad.least = squad.scores.Where(s => s > 0).Min();
        squad.most = squad.scores.Max();
        squad.reach = everyUnit.Max(u => u.unit.reach);
        squad.nearest = everyUnit.Min(u => u.unit.reach);
        squad.big = squad.scores.Select(s => (long)s * 1000000000).Max();
        squad.wide = squad.scores.Select(s => s * 0.5).Min();
    }

    [Simulate]
    static void Lists(ref Squad squad, Query<UnitRow> everyUnit, World world)
    {
        squad.best = 0;
        foreach (var s in squad.scores.Where(s => s > 2))
            squad.best += s;
        var strong = everyUnit.Where(u => u.unit.hp > 5).Select(u => u.unit.hp).ToList(); // expect: PCS0916
        squad.strongCount = strong.Count;
        squad.strongSum = strong[0] + strong[1] + strong[2];
        squad.sorted = squad.units.OrderByDescending(u => world.Get<Unit>(u).hp).ToList(); // expect: PCS0916 PCS0938
        squad.sortedFirst = squad.sorted[0];
        squad.sortedLast = squad.sorted[2];
        squad.ranked = squad.scores.OrderBy(s => s).ToList(); // expect: PCS0916
        squad.rankedFirst = squad.ranked[0];
        squad.order = 0;
        foreach (var unit in everyUnit.Select(u => u.entity).OrderBy(e => world.Get<Unit>(e).reach)) // expect: PCS0916
            squad.order = squad.order * 10 + world.Get<Unit>(unit).hp;
        var copy = squad.scores.ToList();
        copy.Add(1);
        squad.copyCount = copy.Count * 10 + squad.scores.Count;
        var array = squad.scores.Where(s => s > 1).ToArray(); // expect: PCS0916
        squad.arrayLength = array.Length;
        squad.hits = 0;
        foreach (var s in squad.scores.Where(s => s > 6).ToList()) // expect: PCS0916
        {
            squad.scores.Add(s);
            squad.hits += 1;
        }
        squad.scores.RemoveAt(squad.scores.Count - 1);
        squad.scores.RemoveAt(squad.scores.Count - 1);
    }

    [Simulate, With<Squad>]
    static void Mark([With<Unit>] Query<Marked> everyUnit, ref World world)
    {
        // A World that is edited is a `ref` parameter, which no lambda may read: the loop is written out here
        foreach (var unit in everyUnit)
        {
            if (!(world.Get<Unit>(unit.entity).hp == 0)) continue;
            world.Edit(unit.entity, (ref Unit otherUnit) => { otherUnit.marked = true; });
        }
    }

    [Simulate]
    static void Guarded(ref Squad squad)
    {
        if (squad.ready && squad.scores.Any(s => s > 6))
            squad.guarded += 1;
        squad.picked = squad.ready ? squad.scores.Count(s => s > 3) : -1;
        squad.either = !squad.ready || squad.scores.All(s => s > 0) ? 1 : 0;
        squad.within = squad.ready && squad.scores.All(s => s > -5) ? 2 : 1;
        squad.above = Above(squad, 3);
        squad.over = Over(squad, 3);
    }

    static int Above(in Squad squad, int floor)
    {
        return squad.scores.Count(s => s > floor);
    }

    static int Over(in Squad squad, int floor)
    {
        return squad.scores.Where(s => s > floor).Sum();
    }

    [Simulate]
    static void Finds(ref Squad squad, World world)
    {
        squad.found = squad.scores.Find(s => s > 4);
        squad.foundLast = squad.scores.FindLast(s => s < 5);
        squad.index = squad.scores.FindIndex(s => s == 2);
        squad.noIndex = squad.scores.FindIndex(s => s == 99);
        squad.exists = squad.scores.Exists(s => s > 6);
        squad.every = squad.scores.TrueForAll(s => s > -2);
        var all = squad.scores.FindAll(s => s > 3); // expect: PCS0916
        squad.bigs = all.Count;
        squad.hurt = squad.units.Find(u => world.Get<Unit>(u).hp == 0); // expect: PCS0938
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var a = Spawn(new Unit { hp = 3, reach = 1.5f });
        Spawn(new Unit { hp = 8, reach = 0.5f, team = 1 });
        var c = Spawn(new Unit { hp = 0, reach = 4f });
        var d = Spawn(new Unit { hp = 6, reach = 2.5f, team = 1 });
        Spawn(new Unit { hp = 8, reach = 3f });
        Spawn(new Squad
        {
            scores = new List<int> { 4, -1, 7, 2, 7 },
            units = new List<Entity> { a, c, d },
        });
    }
}
