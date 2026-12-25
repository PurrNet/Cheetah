using System;
using System.Collections.Generic;
using System.Linq;

// A plain class and a plain struct the simulation keeps: a method that uses its class's own fields, and one only a
// constructor and an operator run.
[Serializable]
public class Pack
{
    public List<int> items = new List<int>();

    public int Many(int more)
    {
        int Over(int least) => items.Count(IsBig) + least;
        return Over(more);
    }

    static bool IsBig(int item) => item > 2;
}

public struct Tally
{
    public int odd;

    public Tally(List<int> from) => odd = Odd(from);

    public static Tally operator +(Tally a, int more)
    {
        a.odd += Halved(new List<int> { more, more + 1 });
        return a;
    }

    static int Odd(List<int> from) => from.Count(IsOdd);
    static int Halved(List<int> from) => from.Sum(Half);
    static bool IsOdd(int n) => n % 2 != 0;
    static int Half(int n) => n / 2;
}
