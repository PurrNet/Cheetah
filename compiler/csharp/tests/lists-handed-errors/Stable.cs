using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

[Serializable]
public class Horse
{
    public int id;
    public int hp;
}

[Serializable]
public class Barn
{
    public int id;
    public List<Horse> inside = new List<Horse>();
}

// Lists that are copies where a method would change what they hold, and an interface that stands for two kinds
public class Stable : SimulatedIdentity
{
    List<Horse> horses = new List<Horse>();
    List<int> order = new List<int>();
    List<Barn> barns = new List<Barn>();
    int[] scores = new int[4];
    public int n;

    void Tire(List<Horse> all) { foreach (var horse in all) horse.hp--; }

    void Count(IReadOnlyList<int> xs) { n += xs[0]; } // expect: PCS0300

    [Simulate]
    void Picked()
    {
        Tire(horses.Where(h => h.hp > 3).ToList()); // expect: PCS0536 PCS0916
    }

    [Simulate]
    void Kept()
    {
        var fast = horses.Where(h => h.hp > 3).ToList(); // expect: PCS0916
        Tire(fast); // expect: PCS0536
    }

    [Simulate]
    void Both()
    {
        Count(order);
        Count(scores);
    }
}
