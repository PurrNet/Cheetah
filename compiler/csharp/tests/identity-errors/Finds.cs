// What a loop over FindAll<T>() and a query's rows refuse.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// A row that doesn't take its entity
public struct ShieldOnly : IRow
{
    public Shield shield;
}

public struct ShieldRow : IRow
{
    public Entity entity;
    public Shield shield;
}

public struct ShieldStat : IComponent
{
    public int value;
}

public struct ShieldStatRow : IRow
{
    public Entity entity;
    public ShieldStat stat;
}

// A struct's property has no method to be handed the World
public struct Leash : IComponent
{
    public Shield holder;
    public int Left => holder.left; // expect: PCS0521
}

public class Finds : SimulatedIdentity
{
    public Shield nearest;
    public int seen;

    // FindAll is looped over where it's called: its rows are no list to keep
    [Simulate]
    void Keeps()
    {
        var all = FindAll<Shield>(); // expect: PCS0525
        foreach (var shield in all) seen += shield.left;
    }

    // A method other code calls loops too, handed the query by what calls it (../identity-statics), in order: a loop
    // whose steps are asked onto the threads is written in the method the simulation runs
    [Simulate]
    void Calls() => seen = Count();

    int Count()
    {
        int count = 0;
        foreach (var shield in FindAll<Shield>()) count += shield.left;
        foreach (var shield in FindAll<Shield>().Parallel()) count += shield.left; // expect: PCS0525
        return count;
    }

    // Mutating entities inside FindAll<T>().Parallel() is refused in simulated code
    [Simulate]
    void ParallelMutate()
    {
        foreach (var shield in FindAll<Shield>().Parallel())
            shield.left = 0; // expect: PCS0525
    }
}

public static class Rows
{
    [Simulate]
    static void Held(in Leash leash, ref Score score) => score.points += leash.Left;

    // The row's identity as an entity, where the row doesn't take its entity
    [Simulate]
    static void NoEntity(Query<ShieldOnly> shields, in Finds finds, ref Score score)
    {
        foreach (var row in shields)
        {
            if (row.shield == finds.nearest) score.points += 1; // expect: PCS0527
        }
    }

    // A method that changes its fields, called on a query's row, which is read
    [Simulate]
    static void Changes(Query<ShieldRow> shields)
    {
        foreach (var row in shields) row.shield.Take(1); // expect: PCS0522
    }

    // The component an Edit's block changes names no entity: the Edit was given it
    [Simulate]
    static void Edits(in Finds finds, ref World world)
    {
        var mine = finds.nearest;
        world.Edit(mine.entity, (ref Shield shield) =>
        {
            if (shield.entity == mine.entity) shield.left = 0; // expect: PCS0527
        });
    }

    // Mutating struct query rows inside parallel loops in simulated code is refused
    [Simulate]
    static void ParallelRowMutate(Query<ShieldStatRow> stats)
    {
        foreach (ref var row in stats.Parallel())
            row.stat.value = 0; // expect: PCS0525
        Parallel.ForEach(stats, (ref ShieldStatRow row) =>
        {
            row.stat.value = 0; // expect: PCS0525
        });
    }
}
