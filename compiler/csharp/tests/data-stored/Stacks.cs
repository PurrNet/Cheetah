using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

[Serializable]
public class Stack
{
    public int item, count;
    public List<int> added = new List<int>();

    public void Put(int amount, int tick) { count += amount; added.Add(tick); if (added.Count > 4) added.RemoveAt(0); }
}

// Found, or made and stored where there is none, then changed: the bag every game has
public class Stacks : SimulatedIdentity
{
    List<Stack> bag = new List<Stack>(), chest = new List<Stack>(), belt = new List<Stack>();
    public int ticks, state, made, bags, chests, belts;

    int Roll(int below) { state = (state * 1103 + 12345) % 65536; return state / 7 % below; }

    void Give(int item, int amount)
    {
        var stack = bag.Find(s => s.item == item);
        if (stack == null)
        {
            stack = new Stack { item = item };
            stack.added.Add(-1);
            bag.Add(stack);
            made++;
        }
        stack.Put(amount, ticks);
    }

    void Stow(int item, int amount)
    {
        Stack into = null;
        foreach (var stack in chest)
            if (stack.item == item && stack.count < 20) { into = stack; break; }
        if (into == null) chest.Add(into = new Stack { item = item, count = 1 });
        into.count += amount;
        if (into.count > 20) into.added.Add(into.count);
    }

    static int Sum(List<Stack> stacks) { int sum = 0; foreach (var s in stacks) { sum = (sum * 7 + s.item * 3 + s.count) % 100003; foreach (int a in s.added) sum = (sum * 3 + a + 2) % 100003; } return sum; }

    [Simulate]
    void Tick()
    {
        ticks++;
        Give(Roll(6), 1 + Roll(3));
        Stow(Roll(4), 2 + Roll(9));

        var least = belt.OrderBy(s => s.count).FirstOrDefault();
        if (least == null || belt.Count < 3) { least = new Stack(); least.item = ticks; belt.Add(least); }
        least.count += Roll(5);
        least.added.Add(ticks % 9);
        if (least.added.Count > 5) belt.Remove(least);

        if (chest.Count > 9) chest.RemoveRange(0, 5);
        bags = Sum(bag);
        chests = Sum(chest);
        belts = Sum(belt);
    }
}
