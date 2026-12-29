// A struct's starting values are its constructors', as C# has it: `new Foo()` has them, and `default`, a field or an
// element nothing was put in, and what a dictionary answers for a key it hasn't are all zeros.

using System.Collections.Generic;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Stores;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "What default is", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    public const int Start = 5;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Kit());
}

public struct Foo
{
    public int bar = 1;
    public float speed = Rules.Start * 0.5f;
    public int plain;
    public string name = "foo";

    public Foo() { }

    public Foo(int plain)
    {
        this.plain = plain;
        speed = 9;
    }

    public int Sum() => bar * 100 + (int)(speed * 10) + plain + name.Length * 1000;
}

// Its one constructor takes something, so `new Loot()` is no call of it: zeros
public struct Loot
{
    public int count = 3;
    public int Worth { get; set; } = 7;

    public Loot(int worth) => Worth = worth;

    public int Sum() => count * 10 + Worth;
}

public struct Pack
{
    public Foo made = new Foo { plain = 4 };
    public Foo none;
    public Loot loot = new Loot(8);

    public Pack() { }

    public int Sum() => made.Sum() + none.Sum() * 7 + loot.Sum();
}

// A component's struct is one of the match's, whose own starting values an editor shows; its `default` is C#'s too
public struct Mark : IComponent
{
    public int value = 6;
    public int other;

    public Mark() { }
}

public class Kit : SimulatedIdentity
{
    // One of the class's own
    public struct Grip
    {
        public int hold = Rules.Start + 1;
        public int view; // A word of the simulation's language

        public Grip() { }
        public Grip(int view) => this.view = view;

        public int Sum() => hold * 10 + view;
    }

    public Foo unset;
    public Foo made = new Foo();
    public Foo handed = new Foo(2);
    public Pack pack = new Pack();
    public Pack noPack;

    public int fields, news, defaults, elements, missing, nullable, handedOn, returned, marks, kept, stored, grips;

    [Simulate]
    void Look()
    {
        fields = unset.Sum() + noPack.Sum();
        kept = made.Sum() + handed.Sum() + pack.Sum();
        news = new Foo().Sum() + new Foo(2).Sum() + new Foo { bar = 3 }.Sum() + new Loot().Sum() * 3 + new Loot(5).Sum() + new Pack().Sum();
    }

    [Simulate]
    void Nothing()
    {
        Foo a = default;
        var b = default(Foo);
        Foo c = new Foo();
        c = default;
        Pack p = default;
        defaults = a.Sum() + b.Sum() + c.Sum() + p.Sum() + default(Loot).Sum();
        handedOn = Of(default) + Of(new Foo(1)) + Omitted();
        returned = Pick(false).Sum() + Pick(true).Sum();
        Mark mark = default, full = new Mark();
        marks = mark.value + default(Mark).value + full.value * 10;
    }

    [Simulate]
    void Kept()
    {
        var foos = new Foo[2];
        foos[1] = new Foo(3);
        elements = foos[0].Sum() * 7 + foos[1].Sum();
        var named = new Dictionary<int, Foo> { { 1, new Foo(1) } };
        missing = (named.TryGetValue(2, out var no) ? 1 : no.Sum() * 7) + (named.TryGetValue(1, out var yes) ? yes.Sum() : 1);
        Foo? maybe = null;
        nullable = maybe.GetValueOrDefault().Sum();
    }

    // Of another file, in a namespace and generic; and the class's own
    [Simulate]
    void Stored()
    {
        Crate crate = default;
        Box<int> none = default;
        stored = crate.Sum() * 7 + new Crate().Sum() + new Crate(4).Sum() + none.count * 7 + new Box<int>().count + new Box<int> { value = 9 }.Sum(9);
        Grip grip = default;
        grips = grip.Sum() * 7 + new Grip().Sum() + new Grip(3).Sum() + (default(Grip)).Sum() * 7;
    }

    static int Of(Foo foo) => foo.Sum();
    static int Omitted(Foo foo = default) => foo.Sum();
    static Foo Pick(bool made) => made ? new Foo() : default;
}
