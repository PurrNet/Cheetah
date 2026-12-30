using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

// What of a PackedScene simulated code can't have, each with what to write
public partial class BadScenes : SimulatedIdentity
{
    [Export] public PackedScene A;
    [Export] public PackedScene B;
    [Export] public Godot.Collections.Array<PackedScene> Several;
    [Export] public Loot Table; // expect: PCS0910
    public List<List<PackedScene>> Nested = new();
    public HashSet<PackedScene> Set = new();
    static PackedScene Shared;
    public PackedScene Next;
    public BadScenes Kept;
    public int Level;

    // Which scene it is has to be in the code or in the Inspector
    [Simulate]
    void Which()
    {
        AddChild(GD.Load<PackedScene>("res://level_" + Level + ".tscn").Instantiate<BadScenes>()); // expect: PGC0003
        AddChild(GD.Load<PackedScene>("uid://c5r1kq").Instantiate<BadScenes>()); // expect: PGC0003
        AddChild(Shared.Instantiate<BadScenes>()); // expect: PGC0003
        AddChild(Several[0].Instantiate<BadScenes>()); // expect: PGC0003
        AddChild(Table.Scene.Instantiate<BadScenes>()); // expect: PCS0548 PGC0003
    }

    [Simulate]
    void Collected()
    {
        Nested[0].Add(A); // expect: PCS0548
        Set.Add(A); // expect: PCS0547
        foreach (var scene in Set) // expect: PCS0548
            AddChild(scene.Instantiate<BadScenes>());
    }

    // What it makes is kept or added in a line of its own
    [Simulate]
    void Made()
    {
        A.Instantiate<BadScenes>(); // expect: PGC0003
        A.Instantiate<BadScenes>().QueueFree(); // expect: PGC0003
        Kept = A.Instantiate<BadScenes>(); // expect: PGC0003
        AddChild(A?.Instantiate<BadScenes>()); // expect: PCS0132
        AddChild(Level > 2 ? A.Instantiate<BadScenes>() : Kept); // expect: PGC0003
        if (A.Instantiate() is BadScenes made) AddChild(made); // expect: PGC0003
        AddChild(A.Instantiate<Label3D>()); // expect: PGC0003
    }

    // Only which scene it is is the match's
    [Simulate]
    void Asked()
    {
        if (A.ResourcePath == "res://bad.tscn") Level++; // expect: PCS0529
        Next = Level > 3 ? A : B;
        AddChild(Next.Instantiate<BadScenes>());
    }

    // A View has the scene the Inspector set, and this one the match changes
    [View]
    void Shown() => AddChild(Next.Instantiate<Node3D>()); // expect: PCS0553

    [Simulate]
    void Sparks()
    {
        var scene = Level > 3 ? A : B;
        View(() => AddChild(scene.Instantiate<Node3D>())); // expect: PCS0544
    }
}

public partial class Loot : Resource
{
    [Export] public PackedScene Scene;
}
