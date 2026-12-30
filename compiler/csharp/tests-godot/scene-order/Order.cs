using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

namespace Game;

// What a line works out runs once and in C#'s order, wherever a scene is instantiated, added, freed or picked
public partial class Order : SimulatedIdentity
{
    [Export] public PackedScene A, B;
    [Export] public PackedScene[] Waves;
    public static readonly PackedScene Said = GD.Load<PackedScene>("res://unit.tscn");
    public PackedScene Next;
    public Unit Held, Kept;
    public List<Unit> Units = new();
    public int Seen;

    PackedScene Pick() { Seen++; return B; }
    int Roll() { Seen++; return 0; }
    bool Flag() { Seen++; return true; }
    Unit Near() { Seen++; return Held; }

    // One that's freed and never added is no node of the match, but what was worked out for it still ran
    [Simulate]
    void Freed()
    {
        var b = A.Instantiate<Unit>();
        b.Hp = ++Seen;
        Seen *= 10;
        b.QueueFree();
        var c = Pick().Instantiate<Unit>();
        c.Hp = 4;
        c?.QueueFree();
    }

    // `??` works its right side out only where the left has no scene, and the left side once
    [Simulate]
    void Either()
    {
        AddChild((A ?? Pick()).Instantiate<Unit>());
        AddChild((A ?? B).Instantiate<Unit>());
        var scene = Waves[Roll()] ?? Pick();
        AddChild(scene.Instantiate<Unit>());
        Next = Pick() ?? A ?? Pick();
        if ((A ?? Pick()) == B) Seen = 3;
        AddChild(Usual().Instantiate<Unit>());
        AddChild((Near()?.Gun ?? Pick()).Instantiate<Unit>());
        AddChild((Near()?.Known ?? A).Instantiate<Unit>());
        Next = Near()?.Known ?? Said;
    }

    PackedScene Usual() => A ?? Pick();

    // What it's called on comes first, then the node, then any other argument. A line where nobody can tell stays as it is
    [Simulate]
    void Called()
    {
        Near().AddChild(Pick().Instantiate<Unit>()); // expect: PCS0938
        Near().AddSibling(Pick().Instantiate<Unit>());
        Held.AddChild(A.Instantiate<Unit>()); // expect: PCS0938
        AddChild(A.Instantiate<Unit>(), Flag());
        Near().AddChild(Pick().Instantiate<Unit>(), Flag());
        AddSibling(A.Instantiate<Unit>(), true);
        var unit = Pick().Instantiate<Unit>();
        unit.Hp = Roll();
        Near().AddChild(unit, Flag());
        Near().AddChild(Kept, Flag()); // expect: PCS0938
        Kept = Pick().Instantiate<Unit>();
        Near().AddSibling(Kept, Flag());
    }

    // `?.` works nothing out where there is no node. A node in the scene always has a parent
    [Simulate]
    void Asked()
    {
        Near()?.AddChild(Pick().Instantiate<Unit>(), Flag());
        if (Seen > 3) Held?.Target?.AddSibling(Pick().Instantiate<Unit>());
        Near()?.AddChild(Kept, Flag()); // expect: PCS0938
        GetParent()?.AddChild(Pick().Instantiate<Unit>());
        var unit = A.Instantiate<Unit>();
        unit.Hp = 2;
        GetParent()?.AddChild(unit);
    }

    // A property that's always one scene still has what it's read from run
    [Simulate]
    void Constant()
    {
        AddChild(Near().Known.Instantiate<Unit>());
        Next = Near().Known;
        if (Near().Known != null) Seen = 1;
        if (Said == null) Seen = 2;
        AddChild((Seen > 3 ? Near().Known : A).Instantiate<Unit>());
        AddChild(Held.Known.Instantiate<Unit>());
    }

    // A pattern asks as `!= null` does
    [Simulate]
    void Patterns()
    {
        if (Next is { }) Seen = 4;
        if (Next is not { }) Seen = 5;
        if (Next is PackedScene) Seen = 6;
        if (Pick() is { } picked) AddChild(picked.Instantiate<Unit>());
        if ((Seen > 1 ? A : null) is PackedScene one) Next = one;
        if (Next is not PackedScene next) return;
        AddChild(next.Instantiate<Unit>());
    }

    // One that another names is there first, with its own changes up to that line
    [Simulate]
    void Named()
    {
        var a = A.Instantiate<Unit>();
        var b = B.Instantiate<Unit>();
        b.Hp = 7;
        a.Target = b;
        b.Hp = 8; // expect: PCS0906
        AddChild(a);
        AddChild(b);
    }

    [Simulate]
    void NamedLater()
    {
        var a = A.Instantiate<Unit>();
        var b = B.Instantiate<Unit>();
        a.Target = b;
        a.Hp = b.Hp;
        AddChild(b);
        AddChild(a);
        b.Target = a; // expect: PCS0906
    }

    // An index or a node that's asked for by a call is asked for once
    [Simulate]
    void SetOnce()
    {
        Waves[Roll()] ??= B;
        Waves[Roll()] ??= Pick();
        Near().Gun ??= Pick(); // expect: PCS0938
        Near().Target ??= Held;
        if (Seen > 3) Units[Roll()] ??= Near();
        Units[Roll()].Target.Target ??= Near(); // expect: PCS0938
        Next ??= Pick();
    }

    // What can see the node under its parent is read once it's there
    [Simulate]
    void Counted()
    {
        var b = A.Instantiate<Unit>();
        AddChild(b);
        b.Hp = GetChildCount(); // expect: PCS0906
        var c = A.Instantiate<Unit>(); // expect: PCS0938
        Held.AddChild(c);
        c.Hp = Held.Under(); // expect: PCS0906
        c.Target = c.GetParent<Unit>();
        var d = A.Instantiate<Unit>();
        AddChild(d);
        d.Hp = Seen + 2;
    }

    // What one branch says of the node it added is of that branch's, and what every branch says again is said once
    [Simulate]
    void Told()
    {
        var one = A.Instantiate<Unit>();
        one.Hp = Seen;
        if (Seen > 3)
        {
            AddChild(one);
            one.Hp = Roll();
            one.Target = Held;
        }
        else
            AddSibling(one);
        var two = A.Instantiate<Unit>();
        two.Hp = Seen;
        two.Position = Vector3.Up * Roll();
        if (Seen > 4)
        {
            AddChild(two);
            two.Hp = 1;
            two.Position = Vector3.Down;
        }
        else if (Seen > 2)
        {
            two.Hp = 2;
            two.Position = Vector3.Left;
            AddSibling(two);
        }
        else
        {
            AddChild(two);
            two.Hp = Roll();
            two.Position = Vector3.Right;
        }
        var three = A.Instantiate<Unit>();
        three.Hp = 5;
        if (Seen > 1) three.Hp = 6; // expect: PCS0906
        AddChild(three);
        three.Hp += 1;
    }

    // Each way through these adds the node or frees it
    [Simulate]
    void Handed()
    {
        Add(A.Instantiate<Unit>());
        Drop(A.Instantiate<Unit>());
        Kept = A.Instantiate<Unit>();
        Kept.QueueFree();
        var unit = A.Instantiate<Unit>();
        if (Seen > 3)
        {
            unit.Hp = Roll();
            AddChild(unit);
        }
        else
        {
            unit.QueueFree();
        }
        var other = Make();
        if (other != null) AddChild(other);
    }

    // A way that adds the node and leaves is past: the lines after are for one that isn't added
    [Simulate]
    void Leaves()
    {
        if (Held == null) return;
        for (int i = 0; i < 3; i++)
        {
            var one = A.Instantiate<Unit>();
            if (i == Seen)
            {
                Held.AddChild(one);
                continue;
            }
            one.Hp = i; // expect: PCS0906
            AddChild(one);
        }
        var made = A.Instantiate<Unit>();
        switch (Seen)
        {
            case 1: Held.AddChild(made); return;
            case 2: made.Hp = 2; break; // expect: PCS0906
        }
        for (int i = 0; i < 3; i++)
            if (i == Seen)
            {
                AddSibling(made);
                return;
            }
        AddChild(made);
        Held = made;
    }

    // Two places set in a line, and a scene that a `switch` asks for
    [Simulate]
    void Both()
    {
        var unit = A.Instantiate<Unit>();
        var last = Held;
        unit.Target = last = Kept; // expect: PCS0906
        AddChild(unit);
        if (last != null) last.Hp = 3;
        switch (Next) { case null: return; }
        AddChild(Next.Instantiate<Unit>());
    }

    void Add(Unit node)
    {
        if (Seen > 0) AddChild(node);
        else node.QueueFree();
    }

    void Drop(Unit node) => node.QueueFree();

    Unit Make()
    {
        var unit = Pick().Instantiate<Unit>();
        unit.Hp = Roll();
        return unit;
    }
}
