using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// .NET's collections past what the simulation writes of them, each with what to write (tests/identity-lists has
// what it runs).
public class Hoard : SimulatedIdentity
{
    public List<int> scores = new List<int>();
    public List<string> names = new List<string>();
    public List<Vector3> places = new List<Vector3>();
    public Queue<int> orders = new Queue<int>();
    public Stack<int> undo = new Stack<int>();
    public HashSet<int> seen = new HashSet<int>();
    public Dictionary<int, int> stock = new Dictionary<int, int>();
    public Dictionary<int, List<int>> lots = new Dictionary<int, List<int>>();
    public Hoard other;
    public int count;

    List<int> Made() => new List<int> { 1, 2 };

    int Next()
    {
        count += 1;
        return count;
    }

    [Simulate]
    void Lists()
    {
        // A loop is a statement of its own, or the first thing its line works out, on a list this method holds
        if (count > 0 && scores.RemoveAll(s => s < 0) > 0) count = 0; // fine: it runs where the line has it
        other.scores.RemoveAll(s => s < 0); // expect: PCS0551 PCS0906
        Made().Reverse(); // expect: PCS0551
        // An order the simulation knows
        places.Sort(); // expect: PCS0551
        // What is added is a list, an array, a set or a chain of them
        scores.AddRange(stock.Keys); // expect: PCS0551
    }

    [Simulate]
    void Lines()
    {
        // What a queue and a stack are made from
        var fromSet = new Queue<int>(seen); // expect: PCS0551
        var upsideDown = new Stack<int>(undo); // expect: PCS0551
        // What they have: a copy into an array is a loop to write
        orders.CopyTo(new int[4], 0); // expect: PCS0551
        foreach (var order in new Queue<int>(scores)) count += order; // expect: PCS0551
    }

    [Simulate]
    void Maps()
    {
        // A key asked for twice is one that is the same each time
        stock.TryAdd(Next(), 1); // expect: PCS0551
        count = stock.GetValueOrDefault(Next(), 7); // expect: PCS0551
        // Whether it was added, the first thing its line works out; a value `==` doesn't compare
        if (count > 0 && stock.TryAdd(3, 4)) count += 1; // expect: PCS0551
        if (lots.ContainsValue(scores)) count += 1; // expect: PCS0551
    }
}
