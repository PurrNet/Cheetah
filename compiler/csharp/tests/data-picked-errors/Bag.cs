using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

[Serializable] public class Item { public string name = ""; public int count = 1; }
[Serializable] public class Crate { public int count = 1; public int[] list = { 1, 2 }; public List<int> few = new List<int> { 1 }; }

// What a list picked from another can't be read as places of, where an element is changed through it
public class Bag : SimulatedIdentity
{
    List<Item> items = new List<Item>(), spare = new List<Item>();
    int n;

    [Simulate]
    void Queried()
    {
        var top = (from i in items where i.count > 1 select i).ToList(); // expect: PCS0916
        foreach (var t in top) t.count++; // expect: PCS0536
    }

    [Simulate]
    void Unnamed()
    {
        while (items.OrderBy(i => i.count).First().count++ < 3) items.RemoveAt(0); // expect: PCS0536 PCS0550
        while (items.Find(i => i.count > 1).count++ < 3) items.RemoveAt(0); // expect: PCS0536 PCS0550
        items.Where(i => i.count > 1).ToList()[0].count++; // expect: PCS0536 PCS0916
    }

    [Simulate]
    void Mapped()
    {
        var all = items.ToDictionary(i => i.name);
        if (all.ContainsKey("a")) all["a"].count++; // expect: PCS0536
    }

    [Simulate]
    void Moved()
    {
        var top = items.Where(i => i.count > 1).ToList(); // expect: PCS0916
        items.RemoveAt(0);
        top[0].count++; // expect: PCS0536
    }

    [Simulate]
    void Replaced()
    {
        var top = items.Where(i => i.count > 1).ToList(); // expect: PCS0916
        top[0] = new Item(); // expect: PCS0536
        top[1].count++;
    }

    [Simulate]
    void Joined()
    {
        var top = items.Concat(spare).ToList(); // expect: PCS0916
        top[0].count++; // expect: PCS0536
        var both = new List<Item>();
        foreach (var i in items) both.Add(i); // expect: PCS0534
        foreach (var i in spare) both.Add(i); // expect: PCS0534
        both[0].count++;
    }

    [Simulate]
    void HandedOn()
    {
        var top = items.Where(i => i.count > 1).ToList(); // expect: PCS0916
        Count(top); // expect: PCS0536
        foreach (var t in top) t.count++;
    }

    void Count(List<Item> list) { n += list.Count; }

    [Simulate]
    void Chosen()
    {
        (Next() > 1 ? one : two).count = 5; // expect: PCS0536
        (Next() > 1 ? one : two).few[0] += 3; // expect: PCS0536
        (Next() switch { 1 => one, _ => two }).count++; // expect: PCS0536
        n += All().Length;
    }

    Crate one = new Crate(), two = new Crate();
    int Next() => ++n;
    string All() => $"{n} | {one.count} {one.few.Count} | {two.count} {two.few.Count}";
}
