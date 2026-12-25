using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// `null` as C# writes it, where the simulation refuses it: each line says what to write. What lowers is in
// ../identity-nulls.
public class Nulls : SimulatedIdentity
{
    public Wanted target;
    public Wanted other;
    public int seen;
    public float far;
    public int? best;
    public Vector3? aim;
    public Vector3? goal;
    public List<int> list;
    public string label;
    public Action Done;

    static int Half(int? of) => (of ?? 0) / 2;

    int Roll()
    {
        seen += 1;
        return seen;
    }

    Wanted Nearest()
    {
        seen += 1;
        return target;
    }

    // (What the methods below would call, called where it lowers)
    [Simulate]
    void Uses()
    {
        seen = Roll() + Half(best);
        var near = Nearest();
        if (near != null) seen += 1;
        target?.Hurt(1); // expect: PCS0905
    }

    // Code kept in a field that no simulated code sets. (A C# event raised, `Changed?.Invoke(seen);`, is a shown line:
    // ../identity-shown.)
    [Simulate]
    void Calls() => Done?.Invoke(); // expect: PCS1260

    // A `?.` whose value goes where no typed place takes it (an argument, a pattern that declares) is kept in a
    // local before its line (../identity-nulls), which a line can't always have: one that changes something before
    // it reads, a loop's test, an `else if`'s. Each says to keep it in a local of its own.
    [Simulate]
    void Hands() => seen = Roll() + Half(target?.hp); // expect: PCS0132

    [Simulate]
    void Loops()
    {
        while (Half(target?.hp) > seen) seen += 1; // expect: PCS0132
    }

    [Simulate]
    void Declares()
    {
        if (seen > 3) seen = 0;
        else if (target?.hp is int found) seen = found; // expect: PCS0132
    }

    // Arithmetic on what may be missing: what stands beside it C# works out whether or not it is there, and here
    // that would only be where it is; and a sum that nothing takes at once, in a loop's test
    [Simulate]
    void Adds() => seen = (target?.hp + Roll()) ?? 0; // expect: PCS0132

    [Simulate]
    void Sums()
    {
        while (Half(target?.hp + 1) > seen) seen += 1; // expect: PCS0132
    }

    // What C# works out whether or not the value is there, and Purr would only where it is
    [Simulate]
    void Rolls()
    {
        if (target?.hp > Roll()) seen += 1; // expect: PCS0132
    }

    [Simulate]
    void Chances()
    {
        if (target?.hp > UnityEngine.Random.value * 9f) seen += 1; // expect: PCS0132
    }

    [Simulate]
    void Defaults() => seen = best.GetValueOrDefault(Roll()); // expect: PCS0200

    // What names a reference is worked out once in C#, and would be twice: tested, then read
    [Simulate]
    void Searches() => seen = Nearest()?.hp ?? 0; // expect: PCS0132

    [Simulate]
    void Picks()
    {
        var found = Nearest() ?? other; // expect: PCS0132
        if (found != null) seen += 1;
    }

    [Simulate]
    void Tells() => Nearest()?.Tell(); // expect: PCS0132

    // `??=` as a value, and on what is never null
    [Simulate]
    void Fills()
    {
        var filled = target ??= other; // expect: PCS0132
        if (filled != null) seen += 1;
    }

    [Simulate]
    void Makes() => list ??= new List<int>(); // expect: PCS0103

    // A method of the value that may be missing
    [Simulate]
    void Orders() => seen = best?.CompareTo(3) ?? 0; // expect: PCS0132

    // Text is never null
    [Simulate]
    void Texts() => seen = label?.Length ?? 0; // expect: PCS0132

    [Simulate]
    void Blank()
    {
        if (label == null) seen += 1; // expect: PCS0103
    }

    // A method of a component the entity's own may lack, called through `?.`: as a statement, and for its value
    // (a method is handed a component that is there, and here there may be none to hand it)
    [Simulate]
    void Own() => GetComponent<Wanted>()?.Hurt(1); // expect: PCS0132

    [Simulate]
    void OwnValue() => seen = GetComponent<Wanted>()?.Peek(2) ?? 0; // expect: PCS0132

    [Simulate]
    void Looked()
    {
        var mine = GetComponent<Wanted>(); // expect: PCS0901
        mine?.Hurt(1); // expect: PCS0511
    }

    // ...under a cast, which is said once: a cast lowers what it holds once
    [Simulate]
    void Casts() => far = (float)(best?.CompareTo(3) ?? 0); // expect: PCS0132

    // Unity's own `==` of a value that may be missing

    [Simulate]
    void Meets()
    {
        if (aim == goal) seen += 1; // expect: PCS0132
    }

    // Unity's own through a `?.` (a Transform through one is the entity it is of: tests/identity-joins)
    [Simulate]
    void Names() => seen = target?.name.Length ?? 0; // expect: PCS0510

    // A `?.` that changes what the other keeps (`a?.b?.M();` is ../identity-nulls', and what is reached of a body, a
    // Transform or a GameObject ../identity-nulls-reached')
    [Simulate]
    void Marks() => target?.marks.Add(1); // expect: PCS0132
}
