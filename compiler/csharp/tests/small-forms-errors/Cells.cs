using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

public struct Cell
{
    public int x, y;

    // The one C# has for every struct, whose parameter is an `object`
    public override bool Equals(object other) => other is Cell cell && cell.x == x && cell.y == y;
    public override int GetHashCode() => x * 31 + y;
}

public struct Box { public int size; }

public enum Team { Red, Blue }

public struct Bag { public List<int> gems; }

[Serializable] public struct Shot { public float at; public AnimationCurve curve; }

public class Weapon : ScriptableObject
{
    public List<Shot> shots;
    public AnimationCurve[] curves;
    public float reload;
}

// What C# takes and simulated code can't do, each with the line to write instead
public class Cells : SimulatedIdentity
{
    public Cell a, b;
    public Box one, two;
    public Team team, other;
    public Cells friend;
    public Weapon weapon;
    public string title;
    public List<Bag> bags = new List<Bag>();
    public Bag[] racks = new Bag[2];
    int n;
    float power;

    [Simulate]
    void Compared()
    {
        if (a.Equals(b)) n++; // expect: PCS0156
        if (Equals(one, two)) n++; // expect: PCS0156
        if (n.Equals(3)) n++; // expect: PCS0156
        if (team.Equals(other)) n++; // expect: PCS0156
        if (friend.Equals(this)) n++; // expect: PCS0156
        if (title.Equals("a")) n++;
    }

    [Simulate]
    void Texts()
    {
        if (title == null) n++; // expect: PCS0103
        if (title is not null) n++; // expect: PCS0103
        title = null; // expect: PCS0103
        n += title switch { null => 1, _ => 2 }; // expect: PCS0103
        if (n == null) n++; // expect: PCS0103
        if (null != transform.position) n++; // expect: PCS0103
    }

    [Simulate]
    void Curves()
    {
        power = weapon.reload;
        power += weapon.shots[0].at; // expect: PCS0566
        power += weapon.curves[0].Evaluate(0.5f); // expect: PCS0566
    }

    [Simulate]
    void Made()
    {
        new GameObject("Holder"); // expect: PCS0503
    }

    void Put(List<int> into, int gem) { into.Add(gem); }

    [Simulate]
    void Bags()
    {
        foreach (var gems in bags.Select(bag => bag.gems)) gems.Add(7); // expect: PCS0403
        foreach (var bag in bags.Where(b => b.gems.Count > 1)) bag.gems.Add(7); // expect: PCS0403
        foreach (var bag in racks) { Put(bag.gems, 7); bag.gems.Clear(); } // expect: PCS0403
    }
}
