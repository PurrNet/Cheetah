using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

// A method named where a function is taken: .NET's, a static class's, the class's own (which reads its fields), a
// local function
public class Named : SimulatedIdentity
{
    public int ticks, digits, letters, heavy, weights, odd, best, firstOdd, removed, near, ordered, all, local, spaced;
    public int reach = 3;
    string log = "";
    List<int> numbers = new();
    List<Loot> loots = new();
    int[] grid = { 4, 9, 2, 7 };

    bool Near(int n) => n % 10 <= reach;
    int Order(int n) => n % 7;

    [Simulate]
    void Step()
    {
        ticks++;
        log += ticks % 3 == 0 ? "a" : ticks % 5 == 0 ? " " : "7";
        numbers.Add(ticks * 13 % 29);
        loots.Add(new Loot { weight = ticks * 5 % 9, id = "x", price = 2 });
        digits = log.Count(char.IsDigit);
        letters = log.Count(char.IsLetter);
        spaced = log.Any(char.IsWhiteSpace) ? 1 : 0;
        heavy = loots.Count(Rules.IsHeavy);
        weights = loots.Sum(Rules.Weight);
        odd = numbers.Where(Rules.IsOdd).Sum();
        firstOdd = numbers.FirstOrDefault(Rules.IsOdd);
        best = numbers.Aggregate(Rules.Bigger) + grid.Aggregate(ticks, Rules.Bigger);
        near = numbers.Count(Near);
        int item = 0;
        foreach (var n in numbers.OrderBy(Order).ThenByDescending(Rules.Half)) item = item * 31 + n; // expect: PCS0916
        ordered = item;
        all = numbers.TrueForAll(Near) ? 1 : 0;
        all += numbers.Exists(Near) ? 2 : 0;
        int limit = ticks % 11;
        bool Under(int n) => n < limit;
        bool Within(int n) => n < reach + limit;
        local = numbers.Count(Under) * 100 + numbers.Count(Within);
        if (ticks % 8 == 0) removed += numbers.RemoveAll(Rules.IsOdd);
    }
}
