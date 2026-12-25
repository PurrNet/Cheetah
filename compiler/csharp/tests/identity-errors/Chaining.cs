using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// LINQ the simulation writes no loop for, each with what to write (tests/identity-chains has what it runs): a chain
// is one loop, written before the line that reads its result, so it stands where a line can come before it, changes
// nothing, and is made of the steps the simulation has.
public class Chaining : SimulatedIdentity
{
    public List<int> scores = new List<int>();
    public List<Animal> animals = new List<Animal>();
    public List<string> names = new List<string>();
    public Queue<int> orders = new Queue<int>();
    public int count, total;
    public Animal first;
    public string name = "";

    int Roll()
    {
        count += 1;
        return count;
    }

    bool Big(int score) => score > 2;

    [Simulate]
    void Where()
    {
        // Written on what it reads, and taken where it is written
        count = Enumerable.Count(scores); // expect: PCS0550
        var later = scores.Where(s => s > 2); // expect: PCS0550
        // A loop for each row of another
        count = animals.Count(a => scores.Any(s => s == a.legs)); // expect: PCS0550
        // No line before it that runs when it does
        while (scores.Any(s => s > 100)) // expect: PCS0550
            scores.RemoveAt(0);
        if (count > 3) total = 1;
        else if (scores.Any(s => s < 0)) total = 2; // expect: PCS0550
        // Under a `??`
        first = first ?? animals.FirstOrDefault(a => a.legs > 2); // expect: PCS0550
        // What stands before it decides whether it runs, and the line changes something
        total = Roll() > 0 && scores.Any(s => s > 2) ? 1 : 0; // expect: PCS0550
        // What stands before it on the line may change what it reads
        total = Roll() + scores.Count(s => s > count); // expect: PCS0550
        // What it is given changes something
        total = scores.Select(s => s * 2).Contains(Roll()) ? 1 : 0; // expect: PCS0550
    }

    [Simulate]
    void Steps()
    {
        // Steps and ends there is no loop for (../linq-errors has the rest of LINQ's refusals)
        var lookup = scores.ToLookup(s => s % 3); // expect: PCS0550
        total = scores.TakeLast(2).Count(); // expect: PCS0550
        // One sort, before nothing that goes through every row but a list or a place in turn, or joins them to more
        total = scores.OrderBy(s => s % 3).OrderByDescending(s => s).First(); // expect: PCS0550
        count = scores.OrderBy(s => s).Where(s => s > 2).Count(); // expect: PCS0550
        total = scores.OrderBy(s => s).Sum(); // expect: PCS0550
        total = scores.OrderBy(s => s).Concat(scores).First(); // expect: PCS0550
        count = FindAll<Animal>().OrderBy(a => a.legs).ElementAt(1).legs; // expect: PCS0550
        // The first of a sorted chain is found by comparing numbers, enums or text
        name = names.OrderBy(n => n.Length > 2).First(); // expect: PCS0550
        // How a loop goes through its rows is not a chain's to say
        count = FindAll<Animal>().Parallel().Count(a => a.legs > 2); // expect: PCS0550
        // A lambda of one expression that changes nothing, written where it is used
        total = scores.Count(Big); // (read as `s => Big(s)`)
        total = scores.Count(s => { var twice = s * 2; return twice > 2; }); // expect: PCS0550
        total = scores.Count(s => s > Roll()); // expect: PCS0550
        // What a chain reads
        total = new Queue<int>(scores).Count(o => o > 2); // expect: PCS0550
        total = ((IEnumerable<int>)scores).Sum(); // expect: PCS0550
        // Totals of whole numbers and floats, the least and the greatest of those and of text
        count = scores.Select(s => s > 2).Min() ? 1 : 0; // expect: PCS0550
    }
}
