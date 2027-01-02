// Lists, maps and classes of a component as the tick started (`Previous()`): what's read of them is what they had then, in
// place, in a loop, by a lambda and by a helper that's handed one or the whole component, whoever changed them since. Each
// runner changes its own first, and reads its target's after. compiler/tests/e2e/identity_previous_lists_test.c runs it.
using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

public partial class Runner : SimulatedIdentity
{
    public int id, ticks;
    public List<int> marks = new List<int>();
    public int[] lanes = new int[3];
    public Dictionary<int, int> held = new Dictionary<int, int>();
    public Bag bag = new Bag();
    public List<Bag> bags = new List<Bag>();
    public Runner target;
    public int count, first, last, looped, helped, added, mapped, coins, notes, inBags, whole, mine;

    [Simulate]
    void Change()
    {
        Push(marks, ticks);
        if (marks.Count > 4)
            marks.RemoveAt(0);
        lanes[ticks % 3] = ticks;
        held[1] = ticks;
        bag.coins += 2;
        Push(bag.notes, ticks);
        if (ticks == 2)
            bags.Add(new Bag { coins = 7 });
        foreach (var one in bags)
            one.coins++;
        ticks++;
    }

    [Simulate, After(nameof(Change))]
    void Look()
    {
        if (target == null || ticks < 2) // expect: PCS0902
            return;
        count = target.Previous().marks.Count;
        first = target.Previous().marks[0];
        last = target.Previous().marks[count - 1];
        looped = 0;
        foreach (var mark in target.Previous().marks)
            looped = looped * 10 + mark;
        helped = Total(target.Previous().marks);
        added = target.Previous().marks.Where(m => m > 0).Sum(m => m * 2);
        mapped = target.Previous().held.GetValueOrDefault(1) * 10 + target.Previous().lanes[0];
        coins = target.Previous().bag.coins;
        notes = target.Previous().bag.notes.Count;
        inBags = 0;
        for (int i = 0; i < target.Previous().bags.Count; i++)
            inBags += target.Previous().bags[i].coins;
        whole = Whole(target.Previous());
        var copy = target.Previous().marks.ToList();
        copy.Add(5);
        mine = copy.Count * 10 + target.marks.Count; // expect: PCS0902
    }

    static void Push(List<int> to, int what) => to.Add(what);

    static int Total(List<int> of)
    {
        int all = 0;
        foreach (var one in of)
            all += one;
        return all;
    }

    static int Whole(Runner was) => was.ticks * 1000 + was.marks.Count * 100 + was.bag.notes.Count;
}

[Serializable]
public class Bag
{
    public int coins;
    public List<int> notes = new List<int>();
}
